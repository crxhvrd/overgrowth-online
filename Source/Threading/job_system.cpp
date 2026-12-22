//-----------------------------------------------------------------------------
//           Name: job_system.cpp
//      Developer: Overgrowth Online (crxhvrd)
//    Description: See job_system.h.
//        License: Apache-2.0, like the rest of the engine (see LICENSE)
//-----------------------------------------------------------------------------
#include "job_system.h"

#include <Threading/thread_name.h>
#include <Internal/config.h>
#include <Internal/profiler.h>
#include <Logging/logdata.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#if defined(_M_X64) || defined(__x86_64__)
#include <immintrin.h>
#define JOBS_PAUSE() _mm_pause()
#else
#define JOBS_PAUSE() std::this_thread::yield()
#endif

namespace Jobs {

namespace {

using Clock = std::chrono::steady_clock;

constexpr int kSpins = 4000;  // legacy worker budget and unchanged owner join
constexpr int kShortSpin = 192;
constexpr int kBurstSpin = 768;

struct alignas(64) Execution {
    uint64_t ns = 0;
    int chunks = 0;
};

// Only a successful claim pins the metadata until the matching decrement of left.
struct Loop {
    std::atomic<uint64_t> cursor{0};
    int chunks = 0;
    const std::function<void(int, int)>* fn = nullptr;
    int n = 0;
    int grain = 1;
    std::atomic<int> left{0};  // chunks claimed or not that haven't finished
    bool measure = false;
    Execution execution[64];
};

// One descriptor per loop, no queue entry or allocation per chunk. Only the
// owner manages reservations, callable lifetimes and timing aggregation.
constexpr int kGroups = 8;
struct Slot {
    Loop work;
    JobFunction fn;
    uint64_t ticket = 0;
    JobStats* sample = nullptr;
    Clock::time_point dispatched;
    uint64_t dispatch_ns = 0;
};
Slot slots[kGroups];
uint64_t next_ticket = 0;  // never reset on re-init (handles can outlive Drain)
std::atomic<unsigned> active_groups{0};
bool detailed = false;
Stats stats;

uint64_t ElapsedNs(Clock::time_point start) {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
}

std::vector<std::thread> workers;
std::mutex mutex;
std::condition_variable wake;
std::atomic<uint32_t> published{0};  // the generation of the loop to work on
std::atomic<bool> quitting{false};
Loop loop;
uint32_t generation = 0;  // (main thread)
std::thread::id owner;    // the thread that started the pool: the only one that runs loops on it
std::atomic<int64_t> busy_ns{0};
std::atomic<int> violations{0};
std::mutex violation_mutex;
std::set<std::string> violation_sites;

thread_local int t_index = 0;

uint64_t Pack(uint32_t gen, uint32_t pos) {
    return (uint64_t(gen) << 32) | pos;
}

// Chunks of loop `gen` until none are left (or it isn't the loop running any more)
bool RunChunks(Loop& work, uint32_t gen) {
    bool worked = false;
    for (;;) {
        uint64_t c = work.cursor.load(std::memory_order_acquire);
        const uint32_t remaining = uint32_t(c);
        if (uint32_t(c >> 32) != gen || remaining == 0) {
            return worked;
        }
        if (!work.cursor.compare_exchange_weak(c, Pack(gen, remaining - 1), std::memory_order_acq_rel)) {
            continue;
        }
        worked = true;
        const int begin = (work.chunks - int(remaining)) * work.grain;
        const int end = begin + std::min(work.grain, work.n - begin);
        if (work.measure) {
            Execution& e = work.execution[t_index];
            const auto start = Clock::now();
            (*work.fn)(begin, end);
            e.ns += ElapsedNs(start);
            ++e.chunks;
        } else {
            (*work.fn)(begin, end);
        }
        work.left.fetch_sub(1, std::memory_order_acq_rel);
    }
}

void WorkerMain(int index, bool adaptive, bool groups) {
    t_index = index;
    NameCurrentThread(("Jobs " + std::to_string(index)).c_str());
    uint32_t seen = 0;
    int budget = adaptive ? 0 : kSpins;
    for (;;) {
        uint32_t gen = published.load(std::memory_order_acquire);
        for (int spin = 0; gen == seen && spin < budget && !quitting.load(std::memory_order_relaxed); ++spin) {
            JOBS_PAUSE();
            gen = published.load(std::memory_order_acquire);
        }
        const bool parked = gen == seen;
        if (parked) {
            std::unique_lock<std::mutex> lock(mutex);
            wake.wait(lock, [&] { return quitting.load() || published.load() != seen; });
            gen = published.load(std::memory_order_acquire);
        }
        if (quitting.load()) {
            return;
        }
        seen = gen;

        Clock::time_point t0 = Clock::now();
        detail::in_job = true;
        bool worked = RunChunks(loop, gen);
        // Wakes can coalesce. Sweep every published slot, including older
        // groups. A stale mask grants no access to a recycled slot's fields.
        if (groups) {
            unsigned mask = active_groups.load(std::memory_order_acquire);
            for (int i = 0; mask; ++i, mask >>= 1) {
                if (!(mask & 1u)) continue;
                Loop& work = slots[i].work;
                const uint64_t c = work.cursor.load(std::memory_order_acquire);
                if (uint32_t(c)) worked |= RunChunks(work, uint32_t(c >> 32));
            }
        }
        detail::in_job = false;
        busy_ns.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - t0).count(), std::memory_order_relaxed);

        // A late wake that claimed nothing goes straight back to the CV.
        // Only consecutive useful dispatches caught awake grow the budget.
        if (adaptive) {
            if (!worked) budget = 0;
            else if (parked || !budget) budget = kShortSpin;
            else budget = std::min(kBurstSpin, budget * 2);
        }
    }
}

}  // namespace

void Init(int count) {
    if (!workers.empty()) {
        Shutdown();
    }
    if (count < 0) {
        int hardware = (int)std::thread::hardware_concurrency();
        count = config.HasKey("jobs") ? config["jobs"].toNumber<int>() : hardware - 1;
        count = std::max(0, std::min(count, std::max(0, hardware - 1)));
    }
    count = std::min(count, 63);
    owner = std::this_thread::get_id();
    quitting = false;
    published = 0;
    generation = 0;
    loop.cursor = Pack(0, 0);
    const char* value = std::getenv("OGMP_ADAPTIVE_SPIN");
    const bool adaptive = !value || std::strcmp(value, "0") != 0;
    for (int i = 0; i < count; ++i) {
        workers.emplace_back(WorkerMain, i + 1, adaptive, GroupsEnabled());
    }
    LOGI << "Jobs: " << count << " worker threads" << (count == 0 ? " (every loop on the main thread)" : "") << std::endl;
}

bool EnabledByDefault(const char* name) {
    const char* value = std::getenv(name);
    return !value || std::strcmp(value, "0") != 0;
}

void Shutdown() {
    Drain();
    {
        std::lock_guard<std::mutex> lock(mutex);
        quitting = true;
    }
    wake.notify_all();
    for (std::thread& t : workers) {
        t.join();
    }
    workers.clear();
}

int WorkerCount() {
    return (int)workers.size();
}

void ParallelFor(int n, int grain, const std::function<void(int begin, int end)>& fn) {
    ParallelFor(JobCategory::Other, n, grain, fn);
}

void SetDetailedStats(bool enabled) {
    detailed = enabled;
}

Stats TakeStats() {
    Stats result = stats;
    stats = Stats();
    return result;
}

namespace {
uint32_t Publish(Loop& work, int n, int grain, const JobFunction& fn, bool measure, unsigned bit) {
    // The loop's data, then the cursor open for its generation, then the workers told
    work.fn = &fn;
    work.n = n;
    work.grain = grain;
    work.measure = measure;
    work.chunks = 1 + (n - 1) / grain;
    work.left.store(work.chunks, std::memory_order_relaxed);
    uint32_t gen = ++generation;
    if (gen == 0) {
        gen = ++generation;  // (0: no loop yet)
    }
    work.cursor.store(Pack(gen, work.chunks), std::memory_order_release);
    if (bit) active_groups.fetch_or(bit, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(mutex);
        published.store(gen, std::memory_order_release);
    }
    wake.notify_all();
    return gen;
}

uint64_t Join(Loop& work, uint32_t gen, JobStats* sample) {
    // The main thread helps, then waits for chunks still running elsewhere
    detail::in_job = true;
    RunChunks(work, gen);
    detail::in_job = false;
    const bool waiting = sample && work.left.load(std::memory_order_acquire) > 0;
    const auto wait_start = waiting ? Clock::now() : Clock::time_point();
    for (int spin = 0; work.left.load(std::memory_order_acquire) > 0; ++spin) {
        if (spin < kSpins) {
            JOBS_PAUSE();
        } else {
            std::this_thread::yield();
        }
    }
    // The final acquire covers all per-thread writes before completion.
    const uint64_t wait_ns = waiting ? ElapsedNs(wait_start) : 0;
    if (sample) {
        Execution* execution = work.execution;
        sample->wait_ns += wait_ns;
        sample->chunks += work.chunks;
        sample->caller_ns += execution[0].ns;
        for (int i = 1; i <= WorkerCount(); ++i) {
            sample->worker_ns += execution[i].ns;
            sample->participants += execution[i].chunks != 0;
            execution[i] = Execution();
        }
        execution[0] = Execution();
    }
    return wait_ns;
}

void RequireOwner() {
    // Never let a worker wait for itself or silently drop a live handle.
    if (detail::in_job || std::this_thread::get_id() != owner) {
        detail::Violation("Jobs group used outside owner");
        std::terminate();
    }
}

void Release(int index) {
    PROFILER_RANGE(group_wait, "Jobs group wait", 1);
    Slot& slot = slots[index];
    JobStats* sample = slot.sample;
    const auto start = sample ? Clock::now() : Clock::time_point();
    if (sample) {
        const int left = slot.work.left.load(std::memory_order_acquire);
        sample->ready_at_wait += left == 0;
        sample->outstanding_at_wait += left;
        sample->overlap_ns += std::chrono::duration_cast<std::chrono::nanoseconds>(start - slot.dispatched).count();
        sample->group_dispatch_ns += slot.dispatch_ns;
        ++sample->groups;
        ++sample->dispatches;
        sample->items += slot.work.n;
    }
    const auto gen = uint32_t(slot.work.cursor.load(std::memory_order_acquire) >> 32);
    const uint64_t wait_ns = Join(slot.work, gen, sample);
    active_groups.fetch_and(~(1u << index), std::memory_order_release);
    slot.fn = nullptr;
    slot.ticket = 0;
    if (sample) {
        sample->group_join_ns += ElapsedNs(start);
        sample->group_wait_ns += wait_ns;
    }
}
}  // namespace

void ParallelFor(JobCategory category, int n, int grain, const JobFunction& fn) {
    if (n <= 0) return;
    grain = std::max(1, grain);
    const bool local = detail::in_job || std::this_thread::get_id() != owner;
    JobStats* sample = !local && detailed ? &stats[static_cast<int>(category)] : nullptr;
    if (sample) {
        ++sample->dispatches;
        sample->items += n;
    }
    if (local || workers.empty() || n <= grain) {
        const auto start = sample ? Clock::now() : Clock::time_point();
        bool was = detail::in_job;
        detail::in_job = true;  // inline still counts as a job
        fn(0, n);
        detail::in_job = was;
        if (sample) {
            sample->caller_ns += ElapsedNs(start);
            ++sample->chunks;
        }
        return;
    }

    PROFILER_RANGE(dispatch_timer, "Jobs dispatch and join", 1);
    const uint32_t gen = Publish(loop, n, grain, fn, sample != nullptr, 0);
    Join(loop, gen, sample);
}

bool GroupsEnabled() {
    static const bool enabled = EnabledByDefault("OGMP_JOB_GROUPS");
    return enabled;
}

Group::Group(Group&& other) noexcept : slot_(other.slot_), ticket_(other.ticket_) {
    other.slot_ = -1;
}

Group& Group::operator=(Group&& other) noexcept {
    if (this != &other) {
        Wait(*this);
        slot_ = other.slot_;
        ticket_ = other.ticket_;
        other.slot_ = -1;
    }
    return *this;
}

Group::~Group() { Wait(*this); }

Group Dispatch(int n, int grain, JobFunction fn) {
    return Dispatch(JobCategory::Other, n, grain, std::move(fn));
}

Group Dispatch(JobCategory category, int n, int grain, JobFunction fn) {
    Group group;
    grain = std::max(1, grain);
    if (n > grain && !detail::in_job && std::this_thread::get_id() == owner && !workers.empty() && GroupsEnabled()) {
        PROFILER_RANGE(group_dispatch, "Jobs group dispatch", 1);
        const auto start = detailed ? Clock::now() : Clock::time_point();
        for (int i = 0; i < kGroups; ++i) {
            Slot& slot = slots[i];
            if (slot.ticket) continue;
            group.slot_ = i;
            group.ticket_ = slot.ticket = ++next_ticket;
            slot.fn = std::move(fn);
            slot.sample = detailed ? &stats[static_cast<int>(category)] : nullptr;
            Publish(slot.work, n, grain, slot.fn, detailed, 1u << i);
            if (detailed) {
                slot.dispatched = Clock::now();
                slot.dispatch_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(slot.dispatched - start).count();
            }
            return group;
        }
    }
    ParallelFor(category, n, grain, fn);
    return group;
}

int Outstanding(const Group& group) {
    if (group.slot_ < 0) return 0;
    RequireOwner();
    const Slot& slot = slots[group.slot_];
    return slot.ticket == group.ticket_ ? slot.work.left.load(std::memory_order_acquire) : 0;
}

bool Complete(const Group& group) { return Outstanding(group) == 0; }

void Wait(Group& group) {
    if (group.slot_ < 0) return;
    RequireOwner();
    if (slots[group.slot_].ticket == group.ticket_) Release(group.slot_);
    group.slot_ = -1;
}

void Drain() {
    if (!active_groups.load(std::memory_order_acquire)) return;
    RequireOwner();
    for (int i = 0; i < kGroups; ++i) {
        if (slots[i].ticket) Release(i);
    }
}

int ThreadIndex() {
    return t_index;
}

namespace detail {

thread_local bool in_job = false;

bool Violation(const char* what) {
    violations.fetch_add(1, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(violation_mutex);
    if (violation_sites.insert(what).second) {
        LOGE << "Jobs: " << what << " inside a job (thread " << t_index << "): not thread-safe" << std::endl;
    }
    return false;
}

}  // namespace detail

int Violations() {
    return violations.load(std::memory_order_relaxed);
}

double TakeWorkerBusyMs() {
    return busy_ns.exchange(0, std::memory_order_relaxed) / 1.0e6;
}

}  // namespace Jobs
