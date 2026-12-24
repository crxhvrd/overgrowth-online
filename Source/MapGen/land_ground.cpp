// The ground as the game draws it. One sample per metre is 2 million triangles; they are thinned to 300,000, which moves the surface by some
// centimetres (more under cliffs). Everything is set down on the thinned surface, and the same mesh goes to the game (<heightmap>.ground).
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "steady_math.h"
namespace thinning {
#include "thin_mesh.h"
}
#include "land.h"
#include <unordered_map>

namespace land {
static constexpr int kFine = 4, kRow = N * kFine;  // samples of the thinned surface per metre, per row

// The ground by a brook, between the one-metre samples: there the course itself says how high it is
static float bankHeight(const Land& l, float x, float z) {
    float y = l.height(x, z), edge, bed;
    if (!l.stream(x, z, &edge, &bed)) return y;
    // (through the lip of gravel at the mouth too, or the river never reached the brook)
    return mix(y, bed, (1 - smooth(.57f, 2.1f, edge)) * smooth(-1.6f, -.2f, l.cell(grid(x), grid(z)).bank));
}

// Each edge by the water halved, so banks are round and the water's line is theirs. Whether an edge is halved depends on the
// edge alone: the triangles on both sides agree, and no crack opens.
static void refine(Land& l, float longest, float reach) {
    std::unordered_map<uint64_t, int> middles;
    auto middle = [&](int a, int b) {
        if (a > b) std::swap(a, b);
        auto found = middles.emplace(uint64_t(a) << 32 | uint32_t(b), -1);
        if (!found.second) return found.first->second;
        const float ax = l.meshVerts[a * 3], az = l.meshVerts[a * 3 + 2], bx = l.meshVerts[b * 3], bz = l.meshVerts[b * 3 + 2];
        const float x = .5f * (ax + bx), z = .5f * (az + bz);
        float edge, bed;
        if (len(ax - bx, az - bz) > longest || !l.stream(x, z, &edge, &bed) || std::abs(edge) > reach) return -1;
        const int n = int(l.meshVerts.size() / 3);
        l.meshVerts.insert(l.meshVerts.end(), {x, bankHeight(l, x, z), z});
        return found.first->second = n;
    };
    vector<int> faces;
    faces.reserve(l.meshFaces.size() * 2);
    for (size_t f = 0; f < l.meshFaces.size(); f += 3) {
        const int v[3] = {l.meshFaces[f], l.meshFaces[f + 1], l.meshFaces[f + 2]};
        const int m[3] = {middle(v[0], v[1]), middle(v[1], v[2]), middle(v[2], v[0])};
        const int split = (m[0] >= 0) + (m[1] >= 0) + (m[2] >= 0);
        auto add = [&](int a, int b, int c) { faces.insert(faces.end(), {a, b, c}); };
        if (split == 0) {
            add(v[0], v[1], v[2]);
        } else if (split == 3) {
            add(v[0], m[0], m[2]);
            add(m[0], v[1], m[1]);
            add(m[2], m[1], v[2]);
            add(m[0], m[1], m[2]);
        } else {
            int k = 0;  // turned so that edge 0 is halved, and with two halves edge 2 is the whole one
            while (!(m[k] >= 0 && (split == 1 || m[(k + 1) % 3] >= 0))) ++k;
            const int a = v[k], b = v[(k + 1) % 3], c = v[(k + 2) % 3], p = m[k], q = m[(k + 1) % 3];
            if (split == 1) {
                add(a, p, c);
                add(p, b, c);
            } else {
                add(p, b, q);
                add(a, p, q);
                add(a, q, c);
            }
        }
    }
    l.meshFaces.swap(faces);
}

void thin(Land& l) {
    auto mesh = std::make_unique<thinning::Simplify>();
    auto& S = *mesh;
    S.vertices.assign(N * N, {});
    S.triangles.reserve((N - 1) * (N - 1) * 2);
    int kept = 0;
    for (int i = 0; i < N; ++i)
        for (int j = 0; j < N; ++j) {
            auto& p = S.vertices[i * N + j].p;
            p.x = i - H;
            p.y = (int(l.cell(i - H, j - H).y * 160 + 22400.5f) - 22400) / 160.;  // (as the PNG holds it)
            p.z = j - H;
            float edge, bed;
            const auto& c = l.cell(i - H, j - H);
            if (c.bank > -1.6f && c.bank < (l.sea ? 4.5f : 1.8f) && c.water > -80) {  // so does a beach: a straight edge in it is a straight edge of the water
                S.vertices[i * N + j].keep = true;
                ++kept;
            }
            if (l.stream(float(i - H), float(j - H), &edge, &bed) && edge < 2.3f) {  // the ground by a brook stays whole
                S.vertices[i * N + j].keep = true;
                p.y = bankHeight(l, float(i - H), float(j - H));
                ++kept;
            }
        }
    // The same corners in the same order as Terrain::CalculateHighResFaces
    for (int i = 0; i < N - 1; ++i)
        for (int j = 0; j < N - 1; ++j) {
            const int q[6] = {i + j * N, i + 1 + j * N, i + 1 + (j + 1) * N, i + j * N, i + 1 + (j + 1) * N, i + (j + 1) * N};
            for (int k = 0; k < 6; k += 3) {
                thinning::Simplify::Triangle t{};
                for (int m = 0; m < 3; ++m) t.v[m] = q[k + m];
                t.material = -1;
                S.triangles.push_back(t);
            }
        }
    // (with 70,000 it was five centimetres off where one walks, as much as all its bumps: they were gone. Two now)
    S.simplify_mesh(300000 + 2 * kept);
    l.meshVerts.clear();
    l.meshFaces.clear();
    for (auto& v : S.vertices)
        for (double f : {v.p.x, v.p.y, v.p.z}) l.meshVerts.push_back(float(f));
    for (auto& t : S.triangles)
        if (!t.deleted) l.meshFaces.insert(l.meshFaces.end(), t.v, t.v + 3);
    mesh.reset();
    refine(l, 1.5f, 1.15f);
    refine(l, .8f, .42f);

    l.surface.assign(size_t(kRow) * kRow, -1e9f);
    for (size_t f = 0; f < l.meshFaces.size(); f += 3) {
        double x[3], y[3], z[3];
        for (int k = 0; k < 3; ++k) {
            const float* v = &l.meshVerts[l.meshFaces[f + k] * 3];
            x[k] = (v[0] + H) * kFine;
            y[k] = v[1];
            z[k] = (v[2] + H) * kFine;
        }
        const double bx = x[1] - x[0], bz = z[1] - z[0], cx = x[2] - x[0], cz = z[2] - z[0], det = bx * cz - cx * bz;
        if (std::fabs(det) < 1e-7) continue;
        const int x0 = max(0, int(std::ceil(min(x[0], min(x[1], x[2]))))), x1 = min(kRow - 1, int(std::floor(max(x[0], max(x[1], x[2])))));
        const int z0 = max(0, int(std::ceil(min(z[0], min(z[1], z[2]))))), z1 = min(kRow - 1, int(std::floor(max(z[0], max(z[1], z[2])))));
        for (int v = z0; v <= z1; ++v)
            for (int u = x0; u <= x1; ++u) {
                const double px = u - x[0], pz = v - z[0], s = (px * cz - cx * pz) / det, t = (bx * pz - px * bz) / det;
                if (s < -1e-6 || t < -1e-6 || s + t > 1 + 1e-6) continue;
                float& at = l.surface[size_t(v) * kRow + u];
                at = max(at, float(y[0] + s * (y[1] - y[0]) + t * (y[2] - y[0])));
            }
    }
}

float Land::ground(float x, float z) const {
    const float u = std::clamp((x + H) * kFine, 0.f, kRow - 2.f), v = std::clamp((z + H) * kFine, 0.f, kRow - 2.f);
    const int i = int(u), j = int(v);
    const float* a = &surface[size_t(j) * kRow + i];
    const float* b = a + kRow;
    if (min(min(a[0], a[1]), min(b[0], b[1])) < -1e6f) return height(x, z);  // (the outermost rim)
    return mix(mix(a[0], a[1], u - i), mix(b[0], b[1], u - i), v - j);
}

// Everything was planned on the one-metre samples: set it down on the drawn surface, at the same depth, and lower what would
// still stand clear on one side (a trunk across a slope, a stone on a hump).
void settle(Land& l) {
    uneven(l);
    thin(l);
    auto lowest = [&](float x, float z, float radius) {
        float y = l.ground(x, z);
        for (int k = 0; k < 8; ++k) y = min(y, l.ground(x + radius * steady::cos(k * .785398f), z + radius * steady::sin(k * .785398f)));
        return y;
    };
    for (auto& o : l.objects) {
        if (o.kind != Tree && o.kind != Shrub) {  // rocks: deep in the ground already, never less deep
            o.foot.y += min(0.f, l.ground(o.foot.x, o.foot.z) - l.planned(o.foot.x, o.foot.z));
            continue;
        }
        const bool tree = o.kind == Tree && l.baked;
        // (a fir's or a pine's roots are widest up to a metre over its lowest point: that much more of it goes into the ground)
        const float root = tree ? trees[o.model].root * o.scale : 0;
        const float radius = tree ? max(1.25f * trees[o.model].trunk, trees[o.model].wide) * o.scale : .25f * o.radius, sink = (o.kind == Tree ? .21f : .10f) + root;
        const float y = l.ground(o.foot.x, o.foot.z);
        o.foot.y = max(min(y - sink, lowest(o.foot.x, o.foot.z, radius) - .06f - root), y - sink - (tree ? 1.75f : .75f));
    }
    float post = 0;
    for (auto& p : l.props) {
        const float h = p.scale.y * p.mesh->height, before = p.centre.y;
        if (p.support == Tread) continue;  // (set by the water, on the river's bed)
        if (p.support == Mounted) {
            p.centre.y += post;  // (on what was put before it)
            continue;
        }
        auto gap = [&](Point q) { return q.y - l.ground(q.x, q.z); };
        if (p.support == Span) {
            p.centre.y -= max(0.f, max(gap(p.local(-.41f, -.5f, 0)), gap(p.local(.41f, -.5f, 0))) + .1f * h);
        } else {
            const Point v = p.local(p.mesh->contactX, -.5f, p.mesh->contactZ);
            p.centre.y += l.ground(v.x, v.z) - l.planned(v.x, v.z);
            p.centre.y -= max(0.f, gap(p.local(p.mesh->contactX, -.5f, p.mesh->contactZ)) + min(.03f, .15f * h));
            float lifted = 0;
            for (float a : {-.3f, .3f})
                for (float b : {-.3f, .3f}) lifted = max(lifted, gap(p.local(a, -.5f, b)));
            p.centre.y -= min(max(0.f, lifted - .03f), .25f * h);
            if (std::strstr(p.mesh->file, "rubble")) {
                // a heap is nine stones: none may hang over a hollow or a bank (the lowest point of each, in box coordinates)
                static const Point stones[] = {{-.037f, -.308f, .495f}, {.073f, -.285f, -.035f}, {-.163f, -.406f, -.192f}, {.239f, -.469f, .030f}, {-.169f, -.444f, .135f}, {.261f, -.500f, -.338f}, {-.437f, -.238f, -.046f}, {.055f, -.257f, -.419f}, {.472f, -.348f, -.189f}};
                float hung = -.03f;
                for (auto& q : stones) hung = max(hung, gap(p.local(q.x, q.y, q.z)));
                p.centre.y -= min(hung + .03f, .6f * h);
            }
        }
        post = p.centre.y - before;
    }
}
}  // namespace land
