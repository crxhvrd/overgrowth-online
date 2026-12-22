//-----------------------------------------------------------------------------
//           Name: job_system.h
//      Developer: Overgrowth Online (crxhvrd)
//    Description: A small job system for the game update (stage B1 of
//                 docs_perf_plan.md): a pool of worker threads and a parallel
//                 loop the main thread starts and helps with. Config "jobs":
//                 how many workers (0 = none: every loop runs on the calling
//                 thread; default: hardware threads minus one). What runs in a
//                 job must not call scripts, the asset manager or anything else
//                 that isn't thread-safe; CheckNotInJob guards those and counts
//                 what slips through (the test bridge's "perf": job_violations).
//        License: Apache-2.0, like the rest of the engine (see LICENSE)
//-----------------------------------------------------------------------------
#pragma once

#include <array>
#include <cstdint>
#include <functional>

namespace Jobs {

void Init(int workers = -1);  // -1: the config's "jobs", else hardware threads minus one
void Shutdown();
int WorkerCount();
// Cache at the call site, once per switch.
bool EnabledByDefault(const char* name);

// fn(begin, end) over [0, n) in chunks of `grain`, on the workers and the calling
// thread; returns when every chunk is done. One loop at a time, from the main
// thread (the one that called Init); a loop started inside a job, or from another
// thread, runs inline
void ParallelFor(int n, int grain, const std::function<void(int begin, int end)>& fn);

enum class JobCategory {
    Other, Physics, Poses, Ragdolls, Particles, Visibility, Grass, Clusters,
    RenderPackets, RayTracing, Navigation, Network, Count
};

void ParallelFor(JobCategory category, int n, int grain, const std::function<void(int begin, int end)>& fn);

using JobFunction = std::function<void(int, int)>;

// Move-only, confined to the thread that called Init. Destruction joins.
// The pool owns the callable until Wait/Drain. Keep its referents alive and
// stable through that point (declare the group last). Callbacks must not throw,
// block on another group, call scripts or use owner-only engine APIs.
class Group {
   public:
    Group() = default;
    Group(const Group&) = delete;
    Group& operator=(const Group&) = delete;
    Group(Group&& other) noexcept;
    Group& operator=(Group&& other) noexcept;
    ~Group();
    bool Submitted() const { return slot_ >= 0; }  // false for synchronous fallback

   private:
    int slot_ = -1;
    uint64_t ticket_ = 0;
    friend Group Dispatch(JobCategory, int, int, JobFunction);
    friend void Wait(Group&);
    friend int Outstanding(const Group&);
};

// Nested and foreign submissions execute inline, as in ParallelFor. Small
// loops, zero workers, disabled groups and a full pool finish synchronously.
bool GroupsEnabled();
Group Dispatch(JobCategory category, int n, int grain, JobFunction fn);
Group Dispatch(int n, int grain, JobFunction fn);
int Outstanding(const Group& group);  // unfinished chunks, including running ones
bool Complete(const Group& group);    // acquire poll, Wait still releases storage
void Wait(Group& group);
void Drain();  // owner only, before tearing down a scene or the pool

struct JobStats {
    uint64_t dispatches = 0, items = 0, chunks = 0;
    uint64_t worker_ns = 0, caller_ns = 0, wait_ns = 0;
    uint64_t participants = 0;  // sum of distinct workers per dispatch
    uint64_t groups = 0, ready_at_wait = 0, outstanding_at_wait = 0;
    uint64_t group_dispatch_ns = 0, overlap_ns = 0, group_join_ns = 0, group_wait_ns = 0;
};
using Stats = std::array<JobStats, static_cast<int>(JobCategory::Count)>;

// Owner only, between loops. Nested work is included in its outer chunk.
void SetDetailedStats(bool enabled);
Stats TakeStats();

namespace detail {
extern thread_local bool in_job;
bool Violation(const char* what);  // logged once per `what`, counted; false
}  // namespace detail

inline bool InJob() {  // running a loop's chunk (a worker, or the main thread helping)
    return detail::in_job;
}
int ThreadIndex();  // 0: not a worker; 1..WorkerCount(): the workers

// For what must stay out of jobs: false inside one (logged once per `what`, counted).
// Inline: on the hot paths it guards, a thread-local read
inline bool CheckNotInJob(const char* what) {
    return !detail::in_job || detail::Violation(what);
}
int Violations();

double TakeWorkerBusyMs();  // the workers' busy time since the last call

}  // namespace Jobs
