//-----------------------------------------------------------------------------
//           Name: frame_timers.h
//      Developer: Overgrowth Online (crxhvrd)
//    Description: GPU and CPU time of the engine's PROFILER_GPU_ZONE zones per
//                 frame, switched on at run time (config "frame_timers", the
//                 test bridge's "perf"): a GL_TIMESTAMP pair per zone, read
//                 three frames later (never waiting on the GPU), CPU time
//                 beside it, averaged over one-second windows. Digits in zone
//                 names collapse ("Draw frame 812", "movement_object 1234
//                 draw"), so per-object zones add up by type. With
//                 "gl_debug_groups" the zones are also KHR_debug groups
//                 (RenderDoc, Nsight). Stage 0 of docs_gl46_plan.md.
//                 PROFILER_ZONE zones (the game update) are CPU-only zones in
//                 the same tree: phase 0 of docs_perf_plan.md.
//        License: Apache-2.0, like the rest of the engine (see LICENSE)
//-----------------------------------------------------------------------------
#pragma once

#include <Threading/job_system.h>
#include <string>
#include <vector>

namespace FrameTimers {

struct Zone {
    std::string path;  // "Draw frame #/Draw scene/Draw color pass"
    int depth = 0;
    double gpu_ms = 0.0;  // per frame, the zone and what it holds
    double cpu_ms = 0.0;
    double calls = 0.0;     // per frame
    bool cpu_only = false;  // (PROFILER_ZONE: no GPU time)
};

// Render-thread totals for a completed window. Multiple views count separately.
struct Workload {
    uint64_t env_visited = 0, env_candidates = 0, plants_updated = 0, messages_consumed = 0;
    uint64_t frame_visited = 0, frame_callbacks = 0, camera_visited = 0, camera_callbacks = 0;
    uint64_t transparent_visited = 0, transparent_drawn = 0, visible_meshes = 0;
    uint64_t grass_tiles = 0, grass_instances = 0, rt_instances = 0, particles = 0;
};
extern Workload workload;

// Main-thread totals per CPU profiling window. These are native entry
// points shared by AI, player scripts and, for variable reads, replication.
struct ScriptQueries {
    uint64_t sphere_calls = 0;
    uint64_t sphere_contacts = 0;
    uint64_t paths = 0;
    uint64_t nav_rays = 0;
    uint64_t nav_slides = 0;
    uint64_t nav_points = 0;
    uint64_t world_rays = 0;
    uint64_t plant_rays = 0;
    uint64_t character_reads = 0;
    uint64_t int_callbacks = 0;
    uint64_t team_checks = 0;
    uint64_t int_reads = 0;
    uint64_t state_reads = 0;
    uint64_t array_reads = 0;
    uint64_t float_reads = 0;
    uint64_t bool_reads = 0;
    uint64_t path_batches = 0;
    uint64_t batched_paths = 0;
    uint64_t closest_queries = 0;
    uint64_t closest_candidates = 0;
    uint64_t visibility_tests = 0;
    uint64_t visibility_batches = 0;
    uint64_t visibility_segments = 0;
};
extern ScriptQueries queries;
extern bool count_queries;

struct Snapshot {
    uint64_t window_id = 0;
    Jobs::Stats jobs;
    Workload work;
    ScriptQueries queries;
    double window_s = 0.0;
    int frames = 0;           // frames whose GPU times arrived
    double frame_ms = 0.0;    // wall time from one frame to the next
    double frame_ms_max = 0.0;
    double frame_ms_p99 = 0.0;      // the slowest 1% start here ("1% low" = 1000 / this)
    double worker_busy_ms = 0.0;    // the job system's workers, all together, per frame
    std::vector<float> frame_list;  // every frame's wall time in the window, ms
    std::vector<Zone> zones;        // tree order
};

extern bool g_on;
extern bool g_cpu_zones;  // PROFILER_ZONE timed too (config "frame_timers_cpu", default off: ~0.35 ms on a 3 ms frame; the bridge's "perf")
extern bool g_debug_groups;

void SetCpuZones(bool on);

void Init();  // after the GL context: the config's settings
void SetEnabled(bool on);
void BeginFrame();  // Engine::Draw: the results of three frames ago, the window
void Begin(const char* name);
void End();
// A CPU-only zone; `key` (a literal name's address) skips the name's formatting
// and lookup after the first time. Returns the stack depth for EndCpu
int BeginCpu(const char* key, const char* name);
void EndCpu(int depth);
bool OnRenderThread();
// Every zone's times frame by frame (the bridge's "perf_trace"): the next `frames` of them; then as JSON into a file
void StartTrace(int frames);
int TraceLeft();
bool WriteTrace(const char* path);
Snapshot Last();     // the last full one-second window
void DrawOverlay();  // ImGui, with "frame_timers_overlay"

}  // namespace FrameTimers
