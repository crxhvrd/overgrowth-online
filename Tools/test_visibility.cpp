// (Overgrowth Online: cl /EHsc /O2 /ISource Tools\test_visibility.cpp)
#include <Graphics/visibility_area.h>
#include <atomic>
#include <cstdio>
#include <numeric>
#include <random>
#include <thread>

static bool TestOrder() {
    using namespace Visibility;
    const unsigned count = 59192;
    std::mt19937 rng(203);
    std::vector<unsigned> order(count);
    std::iota(order.begin(), order.end(), 0);
    std::shuffle(order.begin(), order.end(), rng);
    std::vector<Area> areas(1024);
    for (unsigned i = 0; i < count; ++i) {
        unsigned cell = rng() % areas.size();
        vec3 center(float(cell % 32 * 32 + rng() % 32) - 512, float(rng() % 64),
                    float(cell / 32 * 32 + rng() % 32) - 512);
        float radius = (1 + rng() % 50) * 0.1f;
        float far_m = radius * 230;
        areas[cell].entries.push_back({center, radius, 0, far_m * far_m, radius * radius * 4900, nullptr, i, order[i]});
    }
    for (auto& a : areas) a.Refit();
    vec4 planes[] = {vec4(1, 0, 1, 10), vec4(-1, 0, 1, 10), vec4(0, 0, -1, 400)};
    for (unsigned frame = 0; frame < 12; ++frame) {
        const bool rays = frame % 2 != 0;
        View view{vec3(0, 20, float(frame) * 23 - 128), planes, rays ? 0 : 3, rays, vec3(0)};
        std::vector<uint8_t> expected(count);
        for (const auto& area : areas) {
            for (const auto& e : area.entries) {
                float d = distance_squared(e.center, view.eye);
                if (d < e.far2 && (!rays || d < e.ray2) && view.Inside(e.center, e.radius))
                    expected[rays ? e.index : e.batch_order] = 1;
            }
        }
        std::shuffle(areas.begin(), areas.end(), rng);
        for (int workers : {1, 4, 15}) {
            std::vector<uint8_t> mask(count);
            std::atomic<size_t> next(0);
            std::vector<std::thread> threads;
            for (int i = 0; i < workers; ++i) {
                threads.emplace_back([&] {
                    for (;;) {
                        size_t area = next.fetch_add(1);
                        if (area >= areas.size()) return;
                        areas[area].Cull(view, mask.data());
                    }
                });
            }
            for (auto& t : threads) t.join();
            if (expected != mask) return false;
        }
    }
    std::puts("59,192 objects, 12 views, identical ordering with 1, 4 and 15 threads");
    return true;
}

int main() {
    using namespace Visibility;
    std::mt19937 rng(192);
    std::uniform_real_distribution<float> real(-1.0f, 1.0f);
    auto random_point = [&](float radius) { return vec3(real(rng), real(rng), real(rng)) * radius; };
    unsigned tests = 0;
    for (int trial = 0; trial < 5000; ++trial) {
        Area area;
        const unsigned n = rng() % 120 + 1;
        vec3 anchor = random_point(1000);
        for (unsigned i = 0; i < n; ++i) {
            float r = float(rng() % 300) / 100;
            float near_m = rng() % 2 ? 0 : rng() % 200;
            float far_m = rng() % 2 ? r * 230 : rng() % 400;
            area.entries.push_back({anchor + random_point(16), r, near_m * near_m,
                                    rng() % 2 ? far_m * far_m : FLT_MAX,
                                    rng() % 2 ? r * r * 4900 : FLT_MAX, nullptr, i, n - i - 1});
        }
        area.Refit();
        for (int j = 0; j < 16; ++j) {
            vec4 planes[9];
            const vec3 eye = anchor + random_point(200);
            for (auto& p : planes) {
                const vec3 normal = random_point(2);
                p = vec4(normal, -dot(normal, anchor) + real(rng) * 25 + 12);
            }
            auto& e = area.entries[0];
            if (j == 0) planes[0] = vec4(1, 0, 0, -e.center[0] - e.radius);
            if (j == 1) e.near2 = distance_squared(e.center, eye);
            if (j == 2) e.far2 = distance_squared(e.center, eye);
            if (j == 3) e.center = anchor + random_point(100);
            if (j <= 3) area.Refit();
            const bool rays = j >= 8;
            View v{eye, planes, rays || j == 1 || j == 2 ? 0 : j == 0 ? 1 : int(rng() % 10),
                   rays, j % 2 && j > 2 ? random_point(50) : vec3(0.0f)};
            std::vector<uint8_t> mask(n);
            area.Cull(v, mask.data());
            for (const auto& obj : area.entries) {
                const float d = distance_squared(obj.center, eye + v.shift);
                bool expected = d >= obj.near2 && d < obj.far2 && (!rays || distance_squared(obj.center, eye) < obj.ray2);
                for (int p = 0; p < v.count; ++p) {
                    if (dot(obj.center, planes[p].xyz()) + planes[p][3] + obj.radius <= 0) expected = false;
                }
                if (expected != (mask[rays ? obj.index : obj.batch_order] != 0)) {
                    std::printf("Mismatch trial %d view %d index %u\n", trial, j, obj.index);
                    return 1;
                }
                ++tests;
            }
        }
    }
    std::printf("%u visibility comparisons passed\n", tests);
    return TestOrder() ? 0 : 1;
}
