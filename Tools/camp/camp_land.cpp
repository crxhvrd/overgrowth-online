// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the land the online camp lies in: one of the game's own generated landscapes (Source/MapGen), with a level place by the
// water made for a fire and eight who sit round it. Everyone sees it from one side, over the fire and the water at the land beyond.
//
//     camp_land --find <first seed> <count>          the best places, best first
//     camp_land <folder> <seed> <x> <z>              make it (Tools/camp/build_camp.py lays the camp's things and trims it)
#include "../../Source/MapGen/land.h"
#include "../../Source/MapGen/map_png.h"
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>

namespace land {
namespace {

struct Place {
    float score = -1e9f, x = 0, z = 0, dx = 0, dz = 0, across = 0, rises = 0;
};

// Toward the water from there
bool toward(const Land& l, float x, float z, float* dx, float* dz) {
    const int a = grid(x), b = grid(z);
    const float u = l.cell(a - 5, b).bank - l.cell(a + 5, b).bank, v = l.cell(a, b - 5).bank - l.cell(a, b + 5).bank, d = len(u, v);
    if (d < 1) return false;
    *dx = u / d;
    *dz = v / d;
    return true;
}

Place judge(const Land& l, float x, float z) {
    Place p;
    p.x = x;
    p.z = z;
    const Cell& c = l.cell(grid(x), grid(z));
    if (c.bank < 11 || c.bank > 19 || c.brook < 14 || c.trail < 7 || c.slope > .22f || c.blocked || c.y - c.water < .8f || c.y - c.water > 3.6f) return p;
    if (!toward(l, x, z, &p.dx, &p.dz)) return p;
    float uneven = 0;
    for (int a = 0; a < 16; ++a) uneven = max(uneven, std::abs(l.height(x + 7 * steady::cos(a * .3927f), z + 7 * steady::sin(a * .3927f)) - c.y));
    if (uneven > 1.7f) return p;
    // How far the water goes on ahead, and how high the land stands beyond it, to either side too
    for (float s = c.bank + 4; s < 330; s += 4) {
        const int a = grid(x + p.dx * s), b = grid(z + p.dz * s);
        if (std::abs(a) > 500 || std::abs(b) > 500 || l.cell(a, b).bank > 0) break;
        p.across = s;
    }
    float sum = 0;
    for (int k = -3; k <= 3; ++k) {
        const float turn = k * .11f, u = p.dx * steady::cos(turn) - p.dz * steady::sin(turn), v = p.dz * steady::cos(turn) + p.dx * steady::sin(turn);
        float high = 0;
        for (float s = 60; s < 480; s += 5) {
            const int a = grid(x + u * s), b = grid(z + v * s);
            if (std::abs(a) > 505 || std::abs(b) > 505) break;
            high = max(high, (l.cell(a, b).y - c.y - 2) / s);
        }
        sum += high / 7;
        p.rises = max(p.rises, high);
    }
    p.score = 2.2f * min(p.across, 170.f) / 170 + 7 * min(sum, .24f) + 5 * min(p.rises, .34f) - .5f * uneven - .06f * std::abs(c.bank - 14);
    return p;
}

vector<Place> places_by_water(const Land& l) {
    vector<Place> best;
    for (int z = -330; z <= 330; z += 4)
        for (int x = -330; x <= 330; x += 4) {
            Place p = judge(l, float(x), float(z));
            if (p.score < 0) continue;
            bool near = false;
            for (auto& b : best)
                if (len(b.x - p.x, b.z - p.z) < 40) {
                    near = true;
                    if (p.score > b.score) b = p;
                    break;
                }
            if (!near) best.push_back(p);
        }
    std::sort(best.begin(), best.end(), [](const Place& a, const Place& b) { return a.score > b.score; });
    return best;
}

// Level ground, open sky, earth trodden about the fire
void make_room(Land& l, const Place& p) {
    const float level = l.height(p.x, p.z);
    for (int v = -26; v <= 26; ++v)
        for (int u = -26; u <= 26; ++u) {
            const int x = grid(p.x) + u, z = grid(p.z) + v;
            Cell& c = l.cells[at(x, z)];
            const float d = len(x - p.x, z - p.z);
            if (c.bank > 1.5f) c.y = mix(c.y, level, smooth(12, 6.5f, d) * smooth(1.5f, 5, c.bank));
            c.opening = min(c.opening, d - 8.5f);
            // (more where one comes and goes: round the seats, down to the water)
            const float ahead = (x - p.x) * p.dx + (z - p.z) * p.dz, side = std::abs((x - p.x) * -p.dz + (z - p.z) * p.dx + 1.3f * noise(float(x), float(z), 7, 9));
            const float ragged = d + 1.5f * noise(float(x), float(z), 3, 5);
            c.wear = max(c.wear, max(smooth(5.4f, 1.6f, ragged), .55f * smooth(1.5f, .3f, side) * smooth(0, 3, ahead) * smooth(0, 1, c.bank)));
        }
}

// Nothing that would stand on the camp, or between it and the water
void clear(Land& l, const Place& p) {
    auto off = [&](float x, float z, float radius, float height, bool tree) {
        const float ahead = (x - p.x) * p.dx + (z - p.z) * p.dz, side = std::abs((x - p.x) * -p.dz + (z - p.z) * p.dx), d = len(x - p.x, z - p.z);
        if (d < 5.2f + min(radius, tree ? .8f : 3.f)) return true;
        if (ahead < -3 && ahead > -11 && side < 3.5f + min(radius, 2.f)) return true;  // (the camera)
        // (what one looks along: a tree to the left and one to the right may lean in)
        const float reach = 5 + .36f * max(0.f, ahead + 6);
        return ahead > 0 && ahead < 60 && side < reach + (tree ? min(radius, 3.f) : 0) && height > (tree ? 0.f : .55f);
    };
    auto& o = l.objects;
    o.erase(std::remove_if(o.begin(), o.end(), [&](const Object& a) { return off(a.foot.x, a.foot.z, a.radius, a.height, a.kind == Tree); }), o.end());
    auto& r = l.props;
    r.erase(std::remove_if(r.begin(), r.end(), [&](const Prop& a) { return off(a.centre.x, a.centre.z, a.radius, a.mesh->height * a.scale.y, false); }), r.end());
}

uint64_t number(const char* s) { return std::strtoull(s, nullptr, 10); }

int run(int argc, char** argv) {
    if (argc == 4 && std::string(argv[1]) == "--find") {
        for (uint64_t seed = number(argv[2]), last = seed + number(argv[3]); seed < last; ++seed) {
            Land l = terrain(seed, 1);
            dress(l);
            auto best = places_by_water(l);
            for (size_t i = 0; i < best.size() && i < 2; ++i)
                std::printf("%.3f seed %llu at %.0f %.0f, water %.0f m, land beyond %.2f, %s, fir %.2f pine %.2f dead %.2f\n", best[i].score, (unsigned long long)seed, best[i].x, best[i].z,
                            best[i].across, best[i].rises, l.look.wood, l.look.fir, l.look.pine, l.look.dead);
        }
        return 0;
    }
    if (argc != 5) throw std::runtime_error("camp_land --find <first seed> <count> | <folder> <seed> <x> <z>");
    const std::string folder = argv[1];
    Land l = terrain(number(argv[2]), 1);
    l.baked = true;
    Place p;
    p.x = float(std::atof(argv[3]));
    p.z = float(std::atof(argv[4]));
    if (!toward(l, p.x, p.z, &p.dx, &p.dz)) throw std::runtime_error("no water near there");
    make_room(l, p);
    populate(l);
    clear(l, p);
    output(l, folder);
    // (for build_camp.py: where it is, and the ground as it is drawn, every half metre)
    std::string text = "{\"fire\":[" + std::to_string(p.x) + "," + std::to_string(l.ground(p.x, p.z)) + "," + std::to_string(p.z) + "],\"ahead\":[" + std::to_string(p.dx) + "," + std::to_string(p.dz) +
                       "],\"water\":" + std::to_string(l.cell(grid(p.x), grid(p.z)).water) + ",\"step\":0.5,\"half\":60,\"ground\":[";
    for (int v = -60; v <= 60; ++v)
        for (int u = -60; u <= 60; ++u) text += (u == -60 && v == -60 ? "" : ",") + std::to_string(l.ground(p.x + .5f * u, p.z + .5f * v));
    // ... and the land's heights, every 8 m: what can be seen from the camp
    text += "],\"land_step\":8,\"land\":[";
    for (int z = -512; z < 512; z += 8)
        for (int x = -512; x < 512; x += 8) text += (x == -512 && z == -512 ? "" : ",") + std::to_string(l.cell(x, z).y);
    if (!mapgen::write_file(folder + "/camp.json", text + "]}\n")) throw std::runtime_error("cannot write camp.json");
    return 0;
}

}  // namespace
}  // namespace land

int main(int argc, char** argv) {
    try {
        return land::run(argc, argv);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "camp_land: %s\n", e.what());
        return 1;
    }
}
