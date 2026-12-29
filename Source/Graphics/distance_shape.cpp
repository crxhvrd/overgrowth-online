// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// See distance_shape.h
#include "distance_shape.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace {

struct V {
    float x, y, z;
    float operator[](int i) const { return i == 0 ? x : i == 1 ? y : z; }
};
V operator-(const V& a, const V& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V operator+(const V& a, const V& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V operator*(const V& a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float Dot(const V& a, const V& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V Cross(const V& a, const V& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

struct Triangle {
    V a, ab, ac;
};

// Squared, from p to the nearest point of the triangle: inside it, or on one of its edges
float DistanceTo(const Triangle& t, const V& p) {
    const V ap = p - t.a;
    const float aa = Dot(t.ab, t.ab), bb = Dot(t.ac, t.ac), ab = Dot(t.ab, t.ac), pa = Dot(ap, t.ab), pb = Dot(ap, t.ac);
    const float det = aa * bb - ab * ab;
    if (det > 1e-20f) {
        const float u = (bb * pa - ab * pb) / det, v = (aa * pb - ab * pa) / det;
        if (u >= 0.0f && v >= 0.0f && u + v <= 1.0f) {
            const V d = ap - t.ab * u - t.ac * v;
            return Dot(d, d);
        }
    }
    const auto edge = [](const V& from, const V& along) {
        const float len = Dot(along, along);
        const float s = len > 1e-20f ? std::max(0.0f, std::min(1.0f, Dot(from, along) / len)) : 0.0f;
        const V d = from - along * s;
        return Dot(d, d);
    };
    return std::min(edge(ap, t.ab), std::min(edge(ap, t.ac), edge(ap - t.ab, t.ac - t.ab)));
}

}  // namespace

bool MakeDistanceShape(const float* vertices, size_t vertex_count, const uint32_t* faces, size_t index_count, bool flipped, bool leafy, float covered,
                       DistanceShape* out) {
    *out = DistanceShape();
    std::vector<Triangle> triangles;
    triangles.reserve(index_count / 3);
    V lo = {FLT_MAX, FLT_MAX, FLT_MAX}, hi = {-FLT_MAX, -FLT_MAX, -FLT_MAX};
    double area = 0.0;
    for (size_t f = 0; f + 2 < index_count; f += 3) {
        V c[3];
        bool good = true;
        for (int k = 0; k < 3; ++k) {
            const size_t i = faces[f + k];
            good = good && i < vertex_count;
            if (good) {
                c[k] = {vertices[i * 3], vertices[i * 3 + 1], vertices[i * 3 + 2]};
                good = std::isfinite(c[k].x) && std::isfinite(c[k].y) && std::isfinite(c[k].z);
            }
        }
        if (!good) {
            continue;
        }
        const Triangle t = {c[0], c[1] - c[0], c[2] - c[0]};
        const V n = Cross(t.ab, t.ac);
        area += 0.5 * std::sqrt((double)Dot(n, n));
        triangles.push_back(t);
        for (const V& p : c) {
            lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
            hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
        }
    }
    if (triangles.empty()) {
        return false;
    }
    const V wide = hi - lo;
    const float longest = std::max(wide.x, std::max(wide.y, wide.z));
    if (!(longest > 1e-4f)) {
        return false;
    }
    // (fine enough for a rock's shape, a hundred thousand points at most)
    const float least = longest / 56.0f;
    const float volume = std::max(wide.x, least * 4.0f) * std::max(wide.y, least * 4.0f) * std::max(wide.z, least * 4.0f);
    const float cell = std::max(least, std::cbrt(volume / 100000.0f));
    // (leaves: the space within this of one is in the crown)
    const float about = leafy ? std::max(cell * 1.2f, longest * 0.045f) : 0.0f;
    const int pad = 2 + (int)std::ceil(about / cell);
    int size[3];
    for (int k = 0; k < 3; ++k) {
        size[k] = (int)std::ceil(wide[k] / cell) + 1 + 2 * pad;
    }
    const V low = {(lo.x + hi.x - (size[0] - 1) * cell) * 0.5f, (lo.y + hi.y - (size[1] - 1) * cell) * 0.5f, (lo.z + hi.z - (size[2] - 1) * cell) * 0.5f};
    const size_t count = (size_t)size[0] * size[1] * size[2];
    const int step[3] = {1, size[0], size[0] * size[1]};
    std::vector<float> away(count, FLT_MAX);
    std::vector<int> nearest(count, -1);
    const auto place = [&](int x, int y, int z) { return V{low.x + x * cell, low.y + y * cell, low.z + z * cell}; };
    // Next to each triangle, exactly
    for (size_t i = 0; i < triangles.size(); ++i) {
        const Triangle& t = triangles[i];
        const V b = t.a + t.ab, c = t.a + t.ac;
        int from[3], to[3];
        for (int k = 0; k < 3; ++k) {
            from[k] = std::max(0, (int)std::floor((std::min(t.a[k], std::min(b[k], c[k])) - low[k]) / cell - 0.5f));
            to[k] = std::min(size[k] - 1, (int)std::ceil((std::max(t.a[k], std::max(b[k], c[k])) - low[k]) / cell + 0.5f));
        }
        for (int z = from[2]; z <= to[2]; ++z) {
            for (int y = from[1]; y <= to[1]; ++y) {
                for (int x = from[0]; x <= to[0]; ++x) {
                    const size_t at = (size_t)z * step[2] + y * step[1] + x;
                    const float d = DistanceTo(t, place(x, y, z));
                    if (d < away[at]) {
                        away[at] = d;
                        nearest[at] = (int)i;
                    }
                }
            }
        }
    }
    // From there outward: a point's nearest triangle is one of its neighbours'
    for (int round = 0; round < 2; ++round) {
        for (int axis = 0; axis < 3; ++axis) {
            for (int way = 1; way >= -1; way -= 2) {
                int n[3];
                for (int k = 0; k < 3; ++k) n[k] = size[k];
                for (int i = 1; i < n[axis]; ++i) {
                    const int along = way > 0 ? i : n[axis] - 1 - i;
                    const int u = (axis + 1) % 3, v = (axis + 2) % 3;
                    for (int q = 0; q < n[v]; ++q) {
                        for (int r = 0; r < n[u]; ++r) {
                            int p[3];
                            p[axis] = along;
                            p[u] = r;
                            p[v] = q;
                            const size_t at = (size_t)p[2] * step[2] + p[1] * step[1] + p[0];
                            const int other = nearest[at - (ptrdiff_t)way * step[axis]];
                            if (other < 0 || other == nearest[at]) continue;
                            const float d = DistanceTo(triangles[other], place(p[0], p[1], p[2]));
                            if (d < away[at]) {
                                away[at] = d;
                                nearest[at] = other;
                            }
                        }
                    }
                }
            }
        }
    }
    // Inside or outside: from each point along the lattice's lines both ways, does one come upon the back of a triangle first? Most of the six
    // ways: it is inside (a rock is often open where it stands on the ground)
    std::vector<uint8_t> backs(leafy ? 0 : count, 0);
    for (int axis = 0; axis < 3 && !leafy; ++axis) {
        const int u = (axis + 1) % 3, v = (axis + 2) % 3;
        struct Crossing {
            float at;
            bool outward;  // (leaving the thing as one goes up the axis)
        };
        std::vector<std::vector<Crossing>> lines((size_t)size[u] * size[v]);
        const float off_u = cell * 0.00131f, off_v = cell * 0.00077f;  // (not straight along the edges of what was made on whole numbers)
        for (const Triangle& t : triangles) {
            const V b = t.a + t.ab, c = t.a + t.ac;
            const V n = Cross(t.ab, t.ac);
            if (std::fabs(n[axis]) < 1e-12f) continue;
            const int from_u = std::max(0, (int)std::floor((std::min(t.a[u], std::min(b[u], c[u])) - low[u]) / cell));
            const int to_u = std::min(size[u] - 1, (int)std::ceil((std::max(t.a[u], std::max(b[u], c[u])) - low[u]) / cell));
            const int from_v = std::max(0, (int)std::floor((std::min(t.a[v], std::min(b[v], c[v])) - low[v]) / cell));
            const int to_v = std::min(size[v] - 1, (int)std::ceil((std::max(t.a[v], std::max(b[v], c[v])) - low[v]) / cell));
            const float det = t.ab[u] * t.ac[v] - t.ab[v] * t.ac[u];
            if (std::fabs(det) < 1e-20f) continue;
            for (int q = from_v; q <= to_v; ++q) {
                for (int r = from_u; r <= to_u; ++r) {
                    const float pu = low[u] + r * cell + off_u - t.a[u], pv = low[v] + q * cell + off_v - t.a[v];
                    const float s = (pu * t.ac[v] - pv * t.ac[u]) / det, w = (pv * t.ab[u] - pu * t.ab[v]) / det;
                    if (s < 0.0f || w < 0.0f || s + w > 1.0f) continue;
                    lines[(size_t)q * size[u] + r].push_back({t.a[axis] + t.ab[axis] * s + t.ac[axis] * w, (n[axis] > 0.0f) != flipped});
                }
            }
        }
        for (int q = 0; q < size[v]; ++q) {
            for (int r = 0; r < size[u]; ++r) {
                auto& line = lines[(size_t)q * size[u] + r];
                if (line.empty()) continue;
                std::sort(line.begin(), line.end(), [](const Crossing& a, const Crossing& b) { return a.at < b.at; });
                size_t next = 0;
                for (int i = 0; i < size[axis]; ++i) {
                    const float at = low[axis] + i * cell;
                    while (next < line.size() && line[next].at <= at) ++next;
                    int p[3];
                    p[axis] = i;
                    p[u] = r;
                    p[v] = q;
                    uint8_t& back = backs[(size_t)p[2] * step[2] + p[1] * step[1] + p[0]];
                    back += next < line.size() && line[next].outward ? 1 : 0;
                    back += next > 0 && !line[next - 1].outward ? 1 : 0;
                }
            }
        }
    }
    out->cell = cell;
    for (int k = 0; k < 3; ++k) {
        out->size[k] = size[k];
        out->low[k] = low[k];
    }
    out->points.resize(count);
    size_t within = 0;
    for (size_t i = 0; i < count; ++i) {
        float d = std::sqrt(away[i]);
        if (leafy) {
            d -= about;
        } else if (backs[i] >= 4) {
            d = -d;
        }
        within += d < 0.0f ? 1 : 0;
        out->depth = std::max(out->depth, -d);
        const float share = std::max(-1.0f, std::min(1.0f, d / (cell * DistanceShape::kReach)));
        out->points[i] = (uint8_t)std::lround(128.0f + share * 127.0f);
    }
    if (leafy) {
        // (leaves that lie every which way show half their area to a ray)
        const double space = std::max<double>(1.0, (double)within) * cell * cell * cell;
        out->leaves = (float)std::max(1e-3, 0.5 * area * covered / space);
    }
    return true;
}
