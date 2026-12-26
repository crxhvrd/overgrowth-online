// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: see bark.h
#include "bark.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numeric>
#include <tuple>

namespace mapgen {

static const Bark kElm{"elm", 2.15, 2.15}, kFir{"fir", 1.8, 1.8}, kPine{"pine", 2.0, 2.0}, kLog{"log", 1.0, 2.0}, kMoss{"log_moss", 1.0, 2.0};

const Bark* bark_for(const std::string& color_map) {
    static const struct { const char* was; const Bark* now; } kSkins[] = {
        {"Elm/Elm_Color", &kElm}, {"simple_conifer_trunk", &kFir}, {"evergreen_bark_clean", &kFir}, {"evergreen_bark_dirty", &kPine},
        {"rotting_bark", &kLog}, {"mossy_bark", &kMoss}};
    for (const auto& s : kSkins) {
        if (color_map.find(s.was) != std::string::npos) return s.now;
    }
    return nullptr;
}

std::string bark_xml(const std::string& model, const Bark& bark) {
    const std::string name = bark.name, path = "Data/Textures/OvergrowthOnline/bark/";
    const std::string shape = &bark == &kMoss ? "log" : name;  // (the same wood under the moss)
    return "<?xml version=\"1.0\" ?>\n<Object>\n\t<Model>" + model + "</Model>\n\t<ColorMap>" + path + name + "_c.png</ColorMap>\n\t<NormalMap>" + path + shape +
           "_n.png</NormalMap>\n\t<MaterialMap>" + path + shape + "_c.png_pbr.png</MaterialMap>\n\t<ShaderName>envobject #TANGENT</ShaderName>\n\t<MaterialPath>Data/Materials/wood.xml</MaterialPath>\n</Object>\n";
}

void lay_bark(std::vector<BarkCorner>* corners, const Bark& bark, double scale) {
    std::vector<BarkCorner>& c = *corners;
    const int tris = (int)c.size() / 3;
    typedef std::tuple<long long, long long, long long> Place;
    const auto place = [](const BarkCorner& k) { return Place(std::llround(k.x * 2000), std::llround(k.y * 2000), std::llround(k.z * 2000)); };
    // The pieces: what hangs together in the picture
    std::vector<int> root(tris);
    std::iota(root.begin(), root.end(), 0);
    const auto find = [&](int i) { while (root[i] != i) i = root[i] = root[root[i]]; return i; };
    std::map<std::tuple<Place, long long, long long>, int> at;
    for (int i = 0; i < tris * 3; ++i) {
        const auto it = at.emplace(std::make_tuple(place(c[i]), std::llround(c[i].u * 20000), std::llround(c[i].v * 20000)), i / 3);
        root[find(i / 3)] = find(it.first->second);
    }
    struct Piece { double area = 0, u = 0, v = 0; std::map<Place, std::vector<std::array<double, 2>>> edge; bool laid = false; std::vector<int> tris; };
    std::map<int, Piece> pieces;
    for (int i = 0; i < tris; ++i) {
        const BarkCorner *a = &c[i * 3], *b = a + 1, *d = a + 2;
        const double e[3] = {b->x - a->x, b->y - a->y, b->z - a->z}, f[3] = {d->x - a->x, d->y - a->y, d->z - a->z};
        const double u1 = b->u - a->u, v1 = b->v - a->v, u2 = d->u - a->u, v2 = d->v - a->v, det = u1 * v2 - u2 * v1;
        const double n[3] = {e[1] * f[2] - e[2] * f[1], e[2] * f[0] - e[0] * f[2], e[0] * f[1] - e[1] * f[0]};
        const double area = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) / 2;
        Piece& p = pieces[find(i)];
        p.tris.push_back(i);
        if (std::abs(det) < 1e-10) continue;
        double along = 0, up = 0;
        for (int k = 0; k < 3; ++k) {
            const double pu = (e[k] * v2 - f[k] * v1) / det, pv = (f[k] * u1 - e[k] * u2) / det;
            along += pu * pu; up += pv * pv;
        }
        p.area += area; p.u += area * std::sqrt(along); p.v += area * std::sqrt(up);
    }
    // Each as large as it is in the world
    std::vector<Piece*> order;
    for (auto& it : pieces) {
        Piece& p = it.second;
        const double ku = p.area > 0 ? p.u / p.area * scale / bark.wide : 1, kv = p.area > 0 ? p.v / p.area * scale / bark.tall : 1;
        for (int t : p.tris) for (int k = 0; k < 3; ++k) {
            BarkCorner& q = c[t * 3 + k];
            q.u *= ku; q.v *= kv;
            p.edge[place(q)].push_back({q.u, q.v});
        }
        order.push_back(&p);
    }
    std::sort(order.begin(), order.end(), [](const Piece* a, const Piece* b) { return a->area > b->area; });
    // The largest stays, each other one is put where its edge meets one already laid: the move that brings most of it nearest
    for (size_t done = 0; done < order.size(); ++done) {
        Piece* next = nullptr; double best = 1e30, by[2] = {0, 0};
        for (Piece* p : order) if (!p->laid) {
            for (Piece* q : order) if (q->laid) {
                std::vector<std::pair<const std::vector<std::array<double, 2>>*, const std::vector<std::array<double, 2>>*>> both;
                for (const auto& e : p->edge) { const auto it = q->edge.find(e.first); if (it != q->edge.end()) both.push_back({&e.second, &it->second}); }
                if (both.size() < 2) continue;
                for (const auto& pair : both) for (const auto& mine : *pair.first) for (const auto& theirs : *pair.second) {
                    const double du = theirs[0] - mine[0], dv = theirs[1] - mine[1];
                    double off = 0;
                    for (const auto& other : both) {
                        double least = 1;
                        for (const auto& a : *other.first) for (const auto& b : *other.second) least = std::min(least, std::hypot(b[0] - a[0] - du, b[1] - a[1] - dv));
                        off += least;
                    }
                    off /= both.size();
                    if (off < best) { best = off; next = p; by[0] = du; by[1] = dv; }
                }
            }
            if (next) break;
        }
        if (!next) {
            for (Piece* p : order) if (!p->laid) { next = p; break; }
        }
        for (int t : next->tris) for (int k = 0; k < 3; ++k) { c[t * 3 + k].u += by[0]; c[t * 3 + k].v += by[1]; }
        for (auto& e : next->edge) for (auto& k : e.second) { k[0] += by[0]; k[1] += by[1]; }
        next->laid = true;
    }
}

}  // namespace mapgen
