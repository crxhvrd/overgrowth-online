//-----------------------------------------------------------------------------
//           Name: job_system_test.cpp
//      Developer: Overgrowth Online (crxhvrd)
//    Description: Unit tests for the job system (Threading/job_system.h)
//        License: Apache-2.0, like the rest of the engine (see LICENSE)
//-----------------------------------------------------------------------------
#include <Threading/job_system.h>

#include <tut/tut.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <set>
#include <thread>
#include <utility>
#include <vector>

namespace tut {
struct datajobs {
    int placeholder;
};

typedef test_group<datajobs> tg_jobs;
tg_jobs test_group_jobs("Jobs");

typedef tg_jobs::object jobs;

// Every index once, whatever the size and the chunk
static bool EachOnce(int n, int grain) {
    std::vector<std::atomic<int>> hits(n);
    for (auto& h : hits) {
        h = 0;
    }
    Jobs::ParallelFor(n, grain, [&](int begin, int end) {
        for (int i = begin; i < end; ++i) {
            hits[i].fetch_add(1);
        }
    });
    for (auto& h : hits) {
        if (h != 1) {
            return false;
        }
    }
    return true;
}

template <>
template <>
void jobs::test<1>() {
    set_test_name("every index once, on workers and inline");
    Jobs::Init(4);
    ensure_equals("workers", Jobs::WorkerCount(), 4);
    ensure("n 1", EachOnce(1, 1));
    ensure("n 7 grain 3", EachOnce(7, 3));
    ensure("n 1000 grain 1", EachOnce(1000, 1));
    ensure("n 100000 grain 64", EachOnce(100000, 64));
    ensure("n 5 grain 100 (inline)", EachOnce(5, 100));
    Jobs::Shutdown();

    Jobs::Init(0);  // ("jobs 0": everything on the calling thread)
    ensure_equals("no workers", Jobs::WorkerCount(), 0);
    ensure("inline n 1000", EachOnce(1000, 8));
    Jobs::Shutdown();
}

template <>
template <>
void jobs::test<2>() {
    set_test_name("loop after loop: no chunk of one runs in another");
    Jobs::Init(6);
    bool ok = true;
    for (int round = 0; round < 3000 && ok; ++round) {
        int n = 1 + (round * 37) % 200;
        ok = EachOnce(n, 1 + round % 5);
    }
    ensure("3000 loops back to back", ok);
    Jobs::Shutdown();
}

template <>
template <>
void jobs::test<3>() {
    set_test_name("the workers do part of it; inside a job, InJob; a nested loop runs inline");
    Jobs::Init(4);
    std::set<std::thread::id> threads;
    std::atomic<int> in_job(0), nested(0);
    std::atomic<int64_t> spin(0);
    std::vector<std::thread::id> who(4000);
    Jobs::ParallelFor(4000, 1, [&](int begin, int end) {
        for (int i = begin; i < end; ++i) {
            who[i] = std::this_thread::get_id();
            in_job += Jobs::InJob() ? 1 : 0;
            for (int k = 0; k < 2000; ++k) {  // (some work, so the workers get chunks)
                spin += k;
            }
        }
        Jobs::ParallelFor(3, 1, [&](int b, int e) { nested += e - b; });
    });
    for (const std::thread::id& id : who) {
        threads.insert(id);
    }
    ensure("more than one thread did it", threads.size() > 1);
    ensure_equals("InJob in every chunk", in_job.load(), 4000);
    ensure("not in a job after", !Jobs::InJob());
    ensure_equals("nested loops ran whole", nested.load() % 3, 0);
    Jobs::Shutdown();
}

template <>
template <>
void jobs::test<4>() {
    set_test_name("CheckNotInJob: true outside, false (and counted) inside");
    Jobs::Init(2);
    ensure("outside", Jobs::CheckNotInJob("a unit test"));
    int before = Jobs::Violations();
    Jobs::ParallelFor(8, 1, [&](int, int) { Jobs::CheckNotInJob("a unit test"); });
    ensure_equals("counted", Jobs::Violations() - before, 8);
    Jobs::Shutdown();
}
template <>
template <>
void jobs::test<5>() {
    set_test_name("short generations, delayed workers and pool restarts");
    bool ok = true;
    std::atomic<bool> delayed(false);
    for (int cycle = 0; cycle < 24 && ok; ++cycle) {
        Jobs::Init(cycle % 6);
        for (int i = 0; i < 256 && ok; ++i) {
            ok = (i & 1) ? EachOnce(2, 1) : EachOnce(257, 1 + i % 127);
        }
        std::atomic<int> done(0);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        Jobs::ParallelFor(128, 1, [&](int begin, int end) {
            if (Jobs::ThreadIndex() != 0) {
                delayed = true;
                std::this_thread::sleep_for(std::chrono::microseconds(20));
            } else if (cycle == 1) {
                while (!delayed && std::chrono::steady_clock::now() < deadline) std::this_thread::yield();
            }
            done += end - begin;  // (with no workers the loop is one call for all of them)
        });
        ok = ok && done == 128;
        Jobs::Shutdown();
    }
    ensure("delayed a worker", delayed.load());
    ensure("all indices completed before return", ok);
}

template <>
template <>
void jobs::test<6>() {
    set_test_name("non-owner and nested calls stay inline, only outer dispatches counted");
    Jobs::Init(3);
    Jobs::TakeStats();
    Jobs::SetDetailedStats(true);
    std::atomic<int> matches(0);
    std::thread other([&] {
        auto caller = std::this_thread::get_id();
        Jobs::ParallelFor(99, 2, [&](int b, int e) {
            if (Jobs::InJob() && caller == std::this_thread::get_id() && b == 0 && e == 99) ++matches;
        });
    });
    Jobs::ParallelFor(33, 4, [&](int, int) {
        auto caller = std::this_thread::get_id();
        Jobs::ParallelFor(8, 1, [&](int b, int e) {
            if (Jobs::InJob() && caller == std::this_thread::get_id() && b == 0 && e == 8) ++matches;
        });
    });
    other.join();
    Jobs::Shutdown();
    Jobs::Init(0);
    bool once = EachOnce(5, 1);
    Jobs::Shutdown();
    Jobs::SetDetailedStats(false);
    const auto sample = Jobs::TakeStats()[0];
    ensure("every inline call ran whole", once && matches == 10);
    ensure("two owner loops", sample.dispatches == 2 && sample.chunks == 10 && sample.items == 38);
    ensure("counters drained", Jobs::TakeStats()[0].dispatches == 0);
}

template <>
template <>
void jobs::test<7>() {
    set_test_name("bounded groups, coalesced wakes, synchronous interleave and slot reuse");
    Jobs::Init(4);
    Jobs::TakeStats();
    Jobs::SetDetailedStats(true);
    std::atomic<int> errors{0};
    const int n = 97, rounds = 100;
    std::vector<std::atomic<int>> hits(n * 10);
    for (auto& hit : hits) hit = 0;
    for (int r = 0; r < rounds; ++r) {
        Jobs::Group pending[10];
        for (int i = 0; i < 10; ++i) {
            // i is a value capture in a temporary callable. The last two
            // submissions must finish synchronously even with groups on.
            pending[i] = Jobs::Dispatch(n, 3, [&, i](int b, int e) {
                if (!Jobs::InJob()) ++errors;
                for (int j = b; j < e; ++j) ++hits[i * n + j];
            });
            if (i >= 8 && !Jobs::Complete(pending[i])) ++errors;
        }
        if (!EachOnce(31, 2)) ++errors;
        for (int i = 9; i >= 0; --i) {
            Jobs::Group moved(std::move(pending[i]));
            if (!Jobs::Complete(pending[i])) ++errors;
            Jobs::Wait(moved);
            Jobs::Wait(moved);
            if (Jobs::Outstanding(moved)) ++errors;
        }
    }
    const auto sample = Jobs::TakeStats()[0];
    Jobs::SetDetailedStats(false);
    Jobs::Shutdown();
    for (auto& hit : hits) if (hit != rounds) ++errors;
    ensure_equals("exact coverage", errors.load(), 0);
    ensure("fallback accounted once", sample.dispatches == rounds * 11);
    ensure("bounded", sample.groups == (Jobs::GroupsEnabled() ? rounds * 8 : 0));
}

template <>
template <>
void jobs::test<8>() {
    set_test_name("group guard, nested and foreign inline execution, automatic joins and drain");
    Jobs::Init(3);
    std::atomic<int> chunks{0}, errors{0};
    const int before = Jobs::Violations();
    auto nested = [&](int, int) {
        const auto caller = std::this_thread::get_id();
        auto inner = Jobs::Dispatch(32, 1, [&](int b, int e) {
            if (caller != std::this_thread::get_id() || b || e != 32 || !Jobs::InJob()) ++errors;
            Jobs::CheckNotInJob("a group unit test");
            ++chunks;
        });
        if (!Jobs::Complete(inner) || !Jobs::InJob()) ++errors;
    };
    {
        auto scope = Jobs::Dispatch(20, 1, nested);
    }
    if (chunks != 20) ++errors;
    std::thread other([&] {
        auto foreign = Jobs::Dispatch(20, 1, nested);
        if (!Jobs::Complete(foreign) || Jobs::InJob()) ++errors;
    });
    other.join();
    auto old = Jobs::Dispatch(10, 1, nested);
    Jobs::Drain();
    if (!Jobs::Complete(old) || chunks != 31) ++errors;
    auto pending = Jobs::Dispatch(9, 1, nested);
    Jobs::Wait(old);  // the slot may now belong to pending
    Jobs::Shutdown();
    if (!Jobs::Complete(pending) || chunks != 40) ++errors;
    Jobs::Init(0);
    pending = Jobs::Dispatch(12, 1, nested);
    if (!Jobs::Complete(pending) || chunks != 41) ++errors;
    Jobs::Shutdown();
    ensure_equals("guard counted nested work", Jobs::Violations() - before, 41);
    ensure_equals("inline and drained", errors.load(), 0);
}
}  // namespace tut
