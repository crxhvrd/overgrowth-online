#pragma once

#include <Math/vec3math.h>
#include <Math/vec4.h>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <vector>

class EnvObject;

namespace Visibility {

struct View {
    vec3 eye;
    const vec4* planes;
    int count;
    bool rays;
    vec3 shift;
    bool triangles = false;  // (a shadow map: a far tree has its triangles there, not its card)

    bool Inside(const vec3& center, float radius) const {
        for (int p = 0; p < count; ++p) {
            if (dot(center, planes[p].xyz()) + planes[p][3] <= -radius) return false;
        }
        return true;
    }
};

constexpr float kRayWhole2 = (48.0f * 48.0f) / (70.0f * 70.0f);  // (EnvObject::kRayWhole to kRaySmall, squared)

struct Entry {
    vec3 center;
    float radius, near2, far2, ray2;
    float ray_near2, ray_far2;  // (what the rays meet: a far tree's triangles, not its card)
    EnvObject* object;
    uint32_t index, batch_order;
};

struct Area {
    std::vector<Entry> entries;
    vec3 lo, hi;
    float radius, min_near, max_near, min_far, max_far, min_ray, max_ray;

    void Extend(const Entry& e) {
        for (int i = 0; i < 3; ++i) {
            lo[i] = std::min(lo[i], e.center[i]);
            hi[i] = std::max(hi[i], e.center[i]);
        }
        radius = std::max(radius, e.radius);
        min_near = std::min(min_near, std::min(e.near2, e.ray_near2));
        max_near = std::max(max_near, std::max(e.near2, e.ray_near2));
        min_far = std::min(min_far, std::min(e.far2, e.ray_far2));
        max_far = std::max(max_far, std::max(e.far2, e.ray_far2));
        min_ray = std::min(min_ray, std::min(e.ray_far2, e.ray2));
        max_ray = std::max(max_ray, std::min(e.ray_far2, e.ray2));
    }

    void Refit() {
        lo = vec3(FLT_MAX);
        hi = vec3(-FLT_MAX);
        min_near = min_far = min_ray = FLT_MAX;
        radius = max_near = max_far = max_ray = 0;
        for (const Entry& e : entries) Extend(e);
    }

    void Cull(const View& v, uint8_t* mask) const {
        if (entries.empty()) return;
        const vec3 origin = v.eye + v.shift;
        const bool separate_ray_eye = v.rays && v.shift != vec3(0.0f);
        const bool combined = v.rays && !separate_ray_eye;
        float dmin = 0, dmax = 0;
        for (int i = 0; i < 3; ++i) {
            const float a = lo[i] - origin[i], b = hi[i] - origin[i];
            const float closest = std::max(0.0f, std::max(a, -b));
            dmin += closest * closest;
            dmax += std::max(a * a, b * b);
        }
        if (dmin >= (combined ? max_ray : max_far) || dmax < min_near) return;
        const bool check_range = dmin < max_near || dmax >= (combined ? min_ray : min_far);
        bool check_planes = false;
        for (int p = 0; p < v.count; ++p) {
            // (Overgrowth Online: bound the same dot product as the sphere test, even for non-unit shadow planes.)
            const vec4& plane = v.planes[p];
            vec3 a, b;
            for (int i = 0; i < 3; ++i) {
                a[i] = plane[i] < 0 ? hi[i] : lo[i];
                b[i] = plane[i] < 0 ? lo[i] : hi[i];
            }
            if (dot(b, plane.xyz()) + plane[3] <= -radius) return;
            if (dot(a, plane.xyz()) + plane[3] <= 0) check_planes = true;
        }
        for (const Entry& e : entries) {
            if (check_range) {
                const float d = distance_squared(e.center, origin);
                if (d < (v.rays || v.triangles ? e.ray_near2 : e.near2) || d >= (v.rays || v.triangles ? e.ray_far2 : e.far2) || (combined && d >= e.ray2)) continue;
            }
            if (separate_ray_eye && distance_squared(e.center, v.eye) >= e.ray2) continue;
            if (check_planes && !v.Inside(e.center, e.radius)) continue;
            // (2: it is on its way out of the rays' scene, EnvObject::RayShare: another size each frame)
            mask[v.rays ? e.index : e.batch_order] = v.rays && distance_squared(e.center, v.eye) > e.ray2 * kRayWhole2 ? 2 : 1;
        }
    }
};

}
