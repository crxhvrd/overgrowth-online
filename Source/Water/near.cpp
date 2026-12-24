// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the water about the camera, places of 8 centimetres. Whatever moves in it pushes it aside; from there it goes on by itself
// as shallow water does (rings, wakes, what comes back from a bank or a rock). Squares of it where nothing moves are asleep. Only for the eye:
// what the game goes by is lake.cpp's still water. Here too is what floats
#include "inside.h"

#include <Graphics/shaders.h>
#include <Graphics/textures.h>
#include <Internal/profiler.h>
#include <Internal/timer.h>
#include <Main/scenegraph.h>
#include <Math/vec2math.h>
#include <Math/vec3math.h>
#include <Math/vec4math.h>
#include <Objects/itemobject.h>
#include <Objects/movementobject.h>
#include <Objects/riggedobject.h>
#include <Physics/bulletobject.h>
#include <Physics/bulletworld.h>
#include <Scripting/angelscript/ascontext.h>
#include <Threading/job_system.h>
#include <Weather/air.h>
#include <Weather/bodyparts.h>
#include <Weather/falling.h>
#include <Weather/snow.h>

#include <map>

extern Timer game_timer;

namespace Water {

namespace {

const int kTile = 32, kTiles = 16, kAcross = kTile * kTiles;
const float kPlace = 0.08f;
const float kThin = 0.13f;       // the deepest it is taken for: rings go at 1.1 metres a second
const float kStep = 1.0f / 60.0f;
const float kReach = 18.0f;      // squares farther from the eye than this come to rest
const float kMost = 0.30f;

struct Tile {
    int x = 1 << 30, z = 1 << 30;
    bool known = false, wet = false, awake = false, send = false;
    bool rocks = false, trails = false, traced = false;  // rocks in it; foam that stays behind them; it has been looked for
    float rests = 0.0f;
};

Tile g_tiles[kTiles * kTiles];
std::vector<float> g_h, g_u, g_v;   // how high over the still water; how fast between this place and the last one, along x and z
std::vector<float> g_deep;          // 0: land or rock
std::vector<float> g_level;
std::vector<float> g_foam, g_foam_to;
std::vector<float> g_trail;         // the foam about what stands in a current, always there
std::vector<unsigned char> g_rock;
std::vector<float> g_body, g_body_to;  // metres of somebody in the water there
std::vector<vec2> g_flow;
std::vector<int> g_touched, g_touched_to;
std::vector<int> g_awake;
TextureRef g_map;
bool g_ready = false, g_any = false, g_puddles = false;
float g_x = 0.0f, g_z = 0.0f;       // the middle
float g_due = 0.0f;
int g_steps = 0;
double g_time = -1.0;
unsigned g_picks = 1;

struct Hit {
    vec3 at, way;
    float size;
};
std::vector<Hit> g_hits;
std::vector<Thrown> g_thrown;
std::map<int, float> g_wait;        // somebody's next splash, seconds from now

float Pick(float from, float to) {
    g_picks = g_picks * 1664525u + 1013904223u;
    return from + (to - from) * ((g_picks >> 8) / 16777216.0f);
}

size_t Index(int x, int z) { return (size_t)(z & (kAcross - 1)) * kAcross + (x & (kAcross - 1)); }
Tile& Of(int x, int z) { return g_tiles[((z >> 5) & (kTiles - 1)) * kTiles + ((x >> 5) & (kTiles - 1))]; }

void Quiet(const Tile& t) {
    for (int z = 0; z < kTile; ++z) {
        const size_t row = Index(t.x * kTile, t.z * kTile + z);
        for (std::vector<float>* v : {&g_h, &g_u, &g_v, &g_foam, &g_foam_to, &g_body, &g_body_to}) {
            std::fill(v->begin() + row, v->begin() + row + kTile, 0.0f);
        }
    }
}

void Know(Tile& t, const SceneGraph* scenegraph, const SnowGround& land) {
    t.known = true;
    t.wet = t.rocks = false;
    for (int z = 0; z < kTile; ++z) {
        for (int x = 0; x < kTile; ++x) {
            const float wx = (t.x * kTile + x + 0.5f) * kPlace, wz = (t.z * kTile + z + 0.5f) * kPlace;
            const size_t i = Index(t.x * kTile + x, t.z * kTile + z);
            vec2 flow(0.0f);
            const float level = Surface(wx, wz, &flow, NULL), ground = land.Land(wx, wz), deep = level - (ground > kNone ? ground : level - 5.0f);
            g_deep[i] = 0.0f;
            g_rock[i] = 0;
            g_flow[i] = flow;
            g_level[i] = level > kNone ? level : ground;
            if (level > kNone && deep > 0.0f && Ice(wx, wz) < 0.01f) {
                g_deep[i] = std::max(0.012f, std::min(kThin, deep));
            } else if (level <= kNone && g_puddles && ground > kNone) {
                g_deep[i] = 0.02f;  // (which of it is a puddle the land's shader knows)
            }
            t.wet = t.wet || g_deep[i] > 0.0f;
        }
    }
    if (!t.wet) {
        return;
    }
    // (rocks and the like, every 32 centimetres)
    const int each = 4;
    for (int z = 0; z < kTile; z += each) {
        for (int x = 0; x < kTile; x += each) {
            const size_t mid = Index(t.x * kTile + x + each / 2, t.z * kTile + z + each / 2);
            if (g_deep[mid] <= 0.0f) {
                continue;
            }
            const vec3 at((t.x * kTile + x + each / 2) * kPlace, g_level[mid], (t.z * kTile + z + each / 2) * kPlace);
            vec3 hit;
            const btCollisionObject* what = scenegraph->bullet_world_->CheckRayCollision(at + vec3(0.0f, 1.2f, 0.0f), at + vec3(0.0f, -0.03f, 0.0f), &hit);
            const BulletObject* object = what != NULL ? (const BulletObject*)what->getUserPointer() : NULL;
            if (object == NULL || object->owner_object == NULL || object->owner_object->GetType() != _env_object) {
                continue;
            }
            // (does it stand in the water, or hang over it as a fallen trunk may? From below one then meets its underside)
            vec3 under;
            const bool stands = scenegraph->bullet_world_->CheckRayCollision(at + vec3(0.0f, 0.02f, 0.0f), at + vec3(0.0f, 1.25f, 0.0f), &under) == NULL || under[1] > hit[1] - 0.04f;
            t.rocks = t.rocks || stands;
            for (int k = 0; k < each * each; ++k) {
                const size_t i = Index(t.x * kTile + x + k % each, t.z * kTile + z + k / each);
                g_deep[i] = 0.0f;
                g_rock[i] = stands ? 1 : 0;
            }
        }
    }
}

// The square of a place, awake; none if there is no water or it is too far off
Tile* Wake(int x, int z, const SceneGraph* scenegraph, const SnowGround& land) {
    Tile& t = Of(x, z);
    if (t.x != x >> 5 || t.z != z >> 5) {
        return NULL;
    }
    if (!t.known) {
        Know(t, scenegraph, land);
    }
    if (!t.wet) {
        return NULL;
    }
    t.awake = true;
    t.rests = 0.0f;
    return &t;
}

float Parts(float runs) { return Smooth(0.12f, 0.8f, runs); }

// What stands in a current parts it: foam before it, a trail of it behind
void Trail(Tile& t) {
    const bool had = t.trails;
    t.traced = true;
    t.trails = false;
    bool rocks = false;
    for (int k = 0; k < 9; ++k) {
        const Tile& o = Of((t.x + k % 3 - 1) * kTile, (t.z + k / 3 - 1) * kTile);
        rocks = rocks || (o.known && o.rocks && std::abs(o.x - t.x) <= 1 && std::abs(o.z - t.z) <= 1);
    }
    const auto rock = [](float x, float z) { return (float)g_rock[Index(Down(x), Down(z))]; };
    for (int z = t.z * kTile; z < (t.z + 1) * kTile; ++z) {
        for (int x = t.x * kTile; x < (t.x + 1) * kTile; ++x) {
            const size_t i = Index(x, z);
            g_trail[i] = 0.0f;
            const float runs = rocks && t.wet && (g_deep[i] > 0.0f || g_rock[i] != 0) ? length(g_flow[i]) : 0.0f;
            if (runs < 0.12f) {
                continue;
            }
            const float wx = g_flow[i][0] / runs, wz = g_flow[i][1] / runs, far = 0.5f + 0.9f * std::min(1.3f, runs);  // metres
            float most = 0.0f;
            for (float back = -0.24f; back < far; back += kPlace) {
                const float cx = x + 0.5f - wx * back / kPlace, cz = z + 0.5f - wz * back / kPlace, wide = 1.0f + 1.6f * std::fabs(back);
                const float much = back < 0.0f ? 0.7f * (1.0f + back / 0.32f) : 0.8f * (1.0f - back / far);
                if (much > most) {
                    most = std::max(most, much * (0.4f * rock(cx, cz) + 0.3f * rock(cx - wz * wide, cz + wx * wide) + 0.3f * rock(cx + wz * wide, cz - wx * wide)));
                }
            }
            g_trail[i] = most * Parts(runs);
            t.trails = t.trails || most > 0.02f;
        }
    }
    t.send = t.send || had || t.trails;
}

// One square a frame, the nearest first: does it stream there, and is there anything in it?
void LookForTrails(const SceneGraph* scenegraph, const SnowGround& land, const vec3& eye) {
    const auto off = [&](int x, int z) {
        const float dx = (x + 0.5f) * kTile * kPlace - eye[0], dz = (z + 0.5f) * kTile * kPlace - eye[2];
        return dx * dx + dz * dz;
    };
    Tile* next = NULL;
    float best = 1e9f;
    for (Tile& t : g_tiles) {
        const float o = off(t.x, t.z);
        if (!t.traced && o < best) {
            best = o;
            next = &t;
        }
    }
    if (next == NULL) {
        return;
    }
    bool streams = false;
    for (int k = 0; k < 64 && !streams; ++k) {
        vec2 flow(0.0f);
        const float level = Surface((next->x * kTile + (k % 8) * 4 + 2) * kPlace, (next->z * kTile + (k / 8) * 4 + 2) * kPlace, &flow, NULL);
        streams = level > kNone && length_squared(flow) > 0.12f * 0.12f;
    }
    if (!streams) {
        next->traced = true;
        if (next->trails) {
            next->trails = false;
            for (int z = 0; z < kTile; ++z) {
                const size_t row = Index(next->x * kTile, next->z * kTile + z);
                std::fill(g_trail.begin() + row, g_trail.begin() + row + kTile, 0.0f);
            }
            next->send = true;
        }
        return;
    }
    // (a trail comes from as far as the square beside it: those have to be known first, one a frame too)
    for (int k = 0; k < 9; ++k) {
        const int x = next->x + (k + 4) % 9 % 3 - 1, z = next->z + (k + 4) % 9 / 3 - 1;  // (its own first)
        Tile& o = Of(x * kTile, z * kTile);
        if (o.x == x && o.z == z && !o.known) {
            Know(o, scenegraph, land);
            return;
        }
    }
    Trail(*next);
}

void Follow(const vec3& eye) {
    const int x0 = (Down(eye[0] / kPlace) >> 5) - kTiles / 2, z0 = (Down(eye[2] / kPlace) >> 5) - kTiles / 2;
    for (int z = z0; z < z0 + kTiles; ++z) {
        for (int x = x0; x < x0 + kTiles; ++x) {
            Tile& t = g_tiles[(z & (kTiles - 1)) * kTiles + (x & (kTiles - 1))];
            if (t.x == x && t.z == z) {
                continue;
            }
            const bool had = t.awake || t.send || t.trails;
            t = Tile();
            t.x = x;
            t.z = z;
            if (had) {
                Quiet(t);
                t.send = true;
                for (int k = 0; k < kTile; ++k) {
                    const size_t row = Index(x * kTile, z * kTile + k);
                    std::fill(g_trail.begin() + row, g_trail.begin() + row + kTile, 0.0f);
                }
            }
        }
    }
    g_x = (x0 + kTiles / 2) * kTile * kPlace;
    g_z = (z0 + kTiles / 2) * kTile * kPlace;
}

// Somebody's part in the water: how much of it is in each place
void Dip(const vec3& a, const vec3& b, float round, const SceneGraph* scenegraph, const SnowGround& land) {
    const float reach = round + 0.05f, ux = b[0] - a[0], uz = b[2] - a[2], len = ux * ux + uz * uz;
    const int x0 = Down((std::min(a[0], b[0]) - reach) / kPlace), x1 = Down((std::max(a[0], b[0]) + reach) / kPlace);
    const int z0 = Down((std::min(a[2], b[2]) - reach) / kPlace), z1 = Down((std::max(a[2], b[2]) + reach) / kPlace);
    for (int z = z0; z <= z1; ++z) {
        for (int x = x0; x <= x1; ++x) {
            const float px = (x + 0.5f) * kPlace - a[0], pz = (z + 0.5f) * kPlace - a[2];
            const float t = len > 1e-6f ? std::max(0.0f, std::min(1.0f, (px * ux + pz * uz) / len)) : 0.0f;
            const float dx = px - ux * t, dz = pz - uz * t, off = std::sqrt(dx * dx + dz * dz);
            if (off >= reach) {
                continue;
            }
            // (a standing one goes through all heights at one place)
            const float up = std::sqrt(std::max(0.0f, round * round - off * off * 0.8f)), low = (len > 1e-3f ? a[1] + (b[1] - a[1]) * t : std::min(a[1], b[1])) - up;
            const float top = (len > 1e-3f ? a[1] + (b[1] - a[1]) * t : std::max(a[1], b[1])) + up;
            const Tile& known = Of(x, z);
            if (known.known && (!known.wet || (known.x == x >> 5 && known.z == z >> 5 && low > g_level[Index(x, z)]))) {
                continue;
            }
            if (Wake(x, z, scenegraph, land) == NULL) {
                continue;
            }
            const size_t i = Index(x, z);
            if (g_deep[i] <= 0.0f) {
                continue;
            }
            const float in = std::min(top, g_level[i]) - std::max(low, g_level[i] - 0.45f);
            if (in > 0.0f) {
                if (g_body_to[i] == 0.0f) {
                    g_touched_to.push_back((int)i);
                }
                g_body_to[i] = std::max(g_body_to[i], in * Smooth(reach, reach * 0.55f, off));
            }
        }
    }
}

void Strike(const Hit& hit, Falling& falling, const SceneGraph* scenegraph, const SnowGround& land) {
    const int cx = Down(hit.at[0] / kPlace), cz = Down(hit.at[2] / kPlace);
    if (Of(cx, cz).x != cx >> 5 || Of(cx, cz).z != cz >> 5) {
        return;
    }
    const float round = 0.10f + 0.30f * hit.size;
    const int r = (int)std::ceil(round * 1.7f / kPlace);
    bool any = false;
    for (int z = cz - r; z <= cz + r; ++z) {
        for (int x = cx - r; x <= cx + r; ++x) {
            const float dx = (x + 0.5f) * kPlace - hit.at[0], dz = (z + 0.5f) * kPlace - hit.at[2], off = std::sqrt(dx * dx + dz * dz) / round;
            if (off > 1.7f || Wake(x, z, scenegraph, land) == NULL) {
                continue;
            }
            const size_t i = Index(x, z);
            if (g_deep[i] <= 0.0f) {
                continue;
            }
            any = true;
            // (a hole, and a wall about it)
            g_h[i] += (off < 1.0f ? -std::cos(off * 1.5708f) : 0.53f * std::sin((off - 1.0f) / 0.7f * 3.1416f)) * std::min(0.22f, 0.03f + 0.11f * hit.size);
            g_foam[i] = std::min(1.0f, g_foam[i] + Smooth(1.6f, 0.2f, off) * std::min(0.8f, 0.02f + 0.42f * hit.size));
        }
    }
    if (!any || Of(cx, cz).known == false) {
        return;
    }
    const float level = g_level[Index(cx, cz)];
    const int drops = (int)std::min(90.0f, 5.0f + 65.0f * hit.size);
    for (int k = 0; k < drops; ++k) {
        const float turn = Pick(0.0f, 6.2832f), out = Pick(0.4f, 1.0f), fast = (0.7f + 2.0f * std::sqrt(hit.size)) * Pick(0.45f, 1.0f);
        const vec3 from(hit.at[0] + std::cos(turn) * round * out, level + 0.02f, hit.at[2] + std::sin(turn) * round * out);
        falling.Spray(from, vec3(std::cos(turn) * fast * 0.55f + hit.way[0] * 0.22f, fast * Pick(0.7f, 1.35f), std::sin(turn) * fast * 0.55f + hit.way[2] * 0.22f), level);
    }
}

void Step() {
    // (the speeds of all of them first, then the heights: nobody reads what another one is writing)
    const float push = 9.81f * kStep / kPlace, much = kStep / kPlace;
    Jobs::ParallelFor((int)g_awake.size(), 4, [&](int begin, int end) {
        for (int n = begin; n < end; ++n) {
            const Tile& t = g_tiles[g_awake[n]];
            const float far = std::sqrt(std::pow((t.x + 0.5f) * kTile * kPlace - g_x, 2.0f) + std::pow((t.z + 0.5f) * kTile * kPlace - g_z, 2.0f));
            const float keeps = far > 15.0f ? 0.93f : 0.9965f;
            for (int z = t.z * kTile; z < (t.z + 1) * kTile; ++z) {
                for (int x = t.x * kTile; x < (t.x + 1) * kTile; ++x) {
                    const size_t i = Index(x, z), l = Index(x - 1, z), b = Index(x, z - 1);
                    g_u[i] = g_deep[i] > 0.0f && g_deep[l] > 0.0f ? (g_u[i] - push * (g_h[i] - g_h[l])) * keeps : 0.0f;
                    g_v[i] = g_deep[i] > 0.0f && g_deep[b] > 0.0f ? (g_v[i] - push * (g_h[i] - g_h[b])) * keeps : 0.0f;
                }
            }
        }
    });
    Jobs::ParallelFor((int)g_awake.size(), 4, [&](int begin, int end) {
        for (int n = begin; n < end; ++n) {
            Tile& t = g_tiles[g_awake[n]];
            float most = 0.0f;
            for (int z = t.z * kTile; z < (t.z + 1) * kTile; ++z) {
                for (int x = t.x * kTile; x < (t.x + 1) * kTile; ++x) {
                    const size_t i = Index(x, z);
                    if (g_deep[i] <= 0.0f) {
                        continue;
                    }
                    const size_t r = Index(x + 1, z), f = Index(x, z + 1), l = Index(x - 1, z), b = Index(x, z - 1);
                    // (a sleeping one beside it gives nothing: its speeds are none)
                    const float out = g_u[r] * 0.5f * (g_deep[i] + g_deep[r]) - g_u[i] * 0.5f * (g_deep[i] + g_deep[l]) + g_v[f] * 0.5f * (g_deep[i] + g_deep[f]) - g_v[i] * 0.5f * (g_deep[i] + g_deep[b]);
                    const float h = std::max(-kMost, std::min(kMost, (g_h[i] - much * out) * (g_deep[i] < 0.03f ? 0.965f : 0.9975f)));
                    // (steep ones break)
                    const float steep = std::fabs(h - g_h[i]) / kStep;
                    if (steep > 1.3f) {
                        g_foam[i] = std::min(1.0f, g_foam[i] + (steep - 1.3f) * 0.03f);
                    }
                    g_h[i] = h;
                    most = std::max(most, std::max(std::fabs(h), g_foam[i] * 0.05f));
                }
            }
            t.rests = most > 0.0011f ? 0.0f : t.rests + kStep;
        }
    });
}

// The foam goes with the current, and falls apart
void Drift(float seconds) {
    const float keeps = std::exp(-seconds * 0.55f);
    Jobs::ParallelFor((int)g_awake.size(), 4, [&](int begin, int end) {
        for (int n = begin; n < end; ++n) {
            const Tile& t = g_tiles[g_awake[n]];
            for (int z = t.z * kTile; z < (t.z + 1) * kTile; ++z) {
                for (int x = t.x * kTile; x < (t.x + 1) * kTile; ++x) {
                    const size_t i = Index(x, z);
                    const float fx = x - (g_flow[i][0] + g_u[i] * 0.4f) * seconds / kPlace, fz = z - (g_flow[i][1] + g_v[i] * 0.4f) * seconds / kPlace;
                    const int cx = Down(fx), cz = Down(fz);
                    const float px = fx - cx, pz = fz - cz;
                    g_foam_to[i] = g_deep[i] <= 0.0f ? 0.0f : std::max(0.0f, keeps * ((g_foam[Index(cx, cz)] * (1.0f - px) + g_foam[Index(cx + 1, cz)] * px) * (1.0f - pz) +
                                                      (g_foam[Index(cx, cz + 1)] * (1.0f - px) + g_foam[Index(cx + 1, cz + 1)] * px) * pz) - 0.01f * seconds);
                }
            }
        }
    });
    for (int n : g_awake) {
        const Tile& t = g_tiles[n];
        for (int z = 0; z < kTile; ++z) {
            const size_t row = Index(t.x * kTile, t.z * kTile + z);
            std::copy(g_foam_to.begin() + row, g_foam_to.begin() + row + kTile, g_foam.begin() + row);
        }
    }
}

void Send() {
    Textures* textures = Textures::Instance();
    static std::vector<float> data(kTile * kTile * 4);
    for (Tile& t : g_tiles) {
        if (!t.awake && !t.send) {
            continue;
        }
        t.send = false;
        for (int z = 0; z < kTile; ++z) {
            for (int x = 0; x < kTile; ++x) {
                const int wx = t.x * kTile + x, wz = t.z * kTile + z;
                const size_t i = Index(wx, wz);
                float* to = &data[((size_t)z * kTile + x) * 4];
                // (at a bank as high as beside it: no step there)
                const auto high = [&](int nx, int nz) {
                    const size_t o = Index(nx, nz);
                    return g_deep[o] > 0.0f ? g_h[o] : g_h[i];
                };
                to[0] = g_h[i];
                to[1] = (high(wx + 1, wz) - high(wx - 1, wz)) / (2.0f * kPlace);
                to[2] = (high(wx, wz + 1) - high(wx, wz - 1)) / (2.0f * kPlace);
                to[3] = std::max(g_foam[i], g_trail[i]);
            }
        }
        textures->UpdatePart(g_map, (t.x & (kTiles - 1)) * kTile, (t.z & (kTiles - 1)) * kTile, kTile, kTile, data.data());
    }
}

void Begin() {
    for (std::vector<float>* v : {&g_h, &g_u, &g_v, &g_deep, &g_level, &g_foam, &g_foam_to, &g_trail, &g_body, &g_body_to}) {
        v->assign((size_t)kAcross * kAcross, 0.0f);
    }
    g_rock.assign((size_t)kAcross * kAcross, 0);
    g_flow.assign((size_t)kAcross * kAcross, vec2(0.0f));
    Textures* textures = Textures::Instance();
    g_map = textures->makeRectangularTexture(kAcross, kAcross, GL_RGBA32F, GL_RGBA);
    for (GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) {
        textures->SetSamplingParameter(g_map, wrap, GL_REPEAT);
    }
    textures->SetSamplingParameter(g_map, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    textures->SetSamplingParameter(g_map, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    textures->SetTextureName(g_map, "Water::Near");
    for (Tile& t : g_tiles) {
        t = Tile();
        t.send = true;
    }
    g_ready = true;
}

}  // namespace

void UpdateNear(SceneGraph* scenegraph, const SnowGround& land, Falling& falling, const vec3& eye, float seconds) {
    const bool puddles = Weather::Now().puddles > 0.12f && Weather::Now().deep < 0.05f;
    if (!g_lake.any && !puddles && !g_puddles) {
        g_any = false;
        g_hits.clear();
        return;
    }
    PROFILER_ZONE(g_profiler_ctx, "Water: near by");
    if (!g_ready) {
        Begin();
    }
    static int ice = 0;
    if (ice != IceState()) {
        // (its waves go on; each square looks again where there is water as somebody next stirs it)
        ice = IceState();
        for (Tile& t : g_tiles) {
            t.known = t.traced = false;
        }
    }
    if (puddles != g_puddles) {
        g_puddles = puddles;
        for (Tile& t : g_tiles) {
            if (t.known || t.awake) {
                t.known = t.traced = false;
                if (t.awake) {  // (the still ones are sent as they are already)
                    Quiet(t);
                    t.awake = false;
                    t.send = true;
                }
            }
        }
    }
    Follow(eye);
    LookForTrails(scenegraph, land, eye);
    g_thrown.clear();
    if (seconds > 0.0f) {
        for (auto& w : g_wait) {
            w.second -= seconds;
        }
        const float back = std::min(seconds, 0.05f);
        for (Object* object : scenegraph->movement_objects_) {
            MovementObject* mo = (MovementObject*)object;
            if (!mo->enabled_ || mo->rigged_object() == NULL || distance_squared(mo->position, eye) > kReach * kReach) {
                continue;
            }
            // (no water within a metre and a half of him: nothing to look for)
            bool wet = puddles;
            for (int k = 0; k < 5 && !wet; ++k) {
                const float level = Surface(mo->position[0] + (k == 1 ? 1.0f : k == 2 ? -1.0f : 0.0f), mo->position[2] + (k == 3 ? 1.0f : k == 4 ? -1.0f : 0.0f), NULL, NULL);
                wet = level > mo->position[1] - 1.6f && level < mo->position[1] + 40.0f;
            }
            if (!wet) {
                continue;
            }
            Weather::EachBodyPart(mo, [&](const vec3& a, const vec3& b, float wide, float thick, const vec3& way) {
                Dip(a, b, wide, scenegraph, land);
                const vec3 low = a[1] < b[1] ? a : b;
                const int x = Down(low[0] / kPlace), z = Down(low[2] / kPlace);
                const Tile& t = Of(x, z);
                if (!t.known || !t.wet || t.x != x >> 5 || t.z != z >> 5 || g_deep[Index(x, z)] <= 0.0f) {
                    return;
                }
                const float under = g_level[Index(x, z)] - (low[1] - thick), was = under + way[1] * back, fast = length(way);
                float& wait = g_wait[mo->GetID()];
                if (under > 0.0f && was <= 0.0f && fast > 0.9f && wait <= 0.0f) {
                    const float shallow = g_deep[Index(x, z)] < 0.03f ? 0.35f : 1.0f;
                    g_hits.push_back({low, way, shallow * std::min(1.6f, (0.02f + wide * 1.4f) * fast * fast * 0.16f)});
                    wait = 0.035f;
                } else if (under <= 0.0f && under > -0.35f && way[1] > 0.4f && Pick(0.0f, 1.0f) < 9.0f * back) {
                    falling.Drip(low, g_level[Index(x, z)]);  // (it runs off what comes out)
                }
            });
        }
        for (Object* object : scenegraph->item_objects_) {
            ItemObject* io = (ItemObject*)object;
            if (io->IsHeld()) {
                continue;
            }
            const vec3 at = io->GetPhysicsPosition(), way = io->GetLinearVelocity();
            if (distance_squared(at, eye) > kReach * kReach || length_squared(way) < 0.04f) {
                continue;
            }
            const float level = Surface(at[0], at[2], NULL, NULL);
            if (level > kNone && at[1] - 0.05f < level && at[1] > level - 0.4f) {
                Dip(at, at, 0.07f, scenegraph, land);
                if (at[1] - way[1] * back > level && at[1] <= level && length(way) > 1.0f) {
                    g_hits.push_back({at, way, std::min(0.9f, 0.05f + 0.012f * length_squared(way))});
                }
            }
        }
        // (what has come into a place pushes the water out of it, what has left it leaves a hole)
        for (int i : g_touched_to) {
            g_h[i] += 0.5f * (g_body_to[i] - g_body[i]);
            g_h[i] = std::max(-kMost, std::min(kMost, g_h[i]));
        }
        for (int i : g_touched) {
            if (g_body_to[i] == 0.0f && g_body[i] > 0.0f) {
                g_h[i] = std::max(-kMost, g_h[i] - 0.5f * g_body[i]);
                g_body[i] = 0.0f;
            }
        }
        for (int i : g_touched_to) {
            g_body[i] = g_body_to[i];
            g_body_to[i] = 0.0f;
            // (a current breaks on him, and carries that away)
            const float runs = length(g_flow[i]);
            if (runs > 0.12f) {
                g_foam[i] = std::max(g_foam[i], 0.62f * Parts(runs) * std::min(1.0f, g_body[i] / 0.12f));
            }
        }
        g_touched.swap(g_touched_to);
        g_touched_to.clear();
        for (const Hit& hit : g_hits) {
            g_thrown.push_back({hit.at, hit.size});
            Strike(hit, falling, scenegraph, land);
        }
    }
    g_hits.clear();
    g_due = std::min(g_due + seconds, 3.0f * kStep);
    while (g_due >= kStep) {
        g_due -= kStep;
        // (rings and foam that come to the edge of a square wake the next one)
        for (int n = 0; n < kTiles * kTiles; ++n) {
            const Tile t = g_tiles[n];
            if (!t.awake) {
                continue;
            }
            const auto edge = [&](int x, int z, int dx, int dz, int nx, int nz) {
                const float mx = (nx + 0.5f) * kTile * kPlace - g_x, mz = (nz + 0.5f) * kTile * kPlace - g_z;
                if (mx * mx + mz * mz > kReach * kReach || Of(nx * kTile, nz * kTile).awake) {
                    return;
                }
                for (int i = 0; i < kTile; ++i) {
                    const size_t at = Index(x + dx * i, z + dz * i);
                    if (std::fabs(g_h[at]) > 0.002f || g_foam[at] > 0.05f) {
                        Wake(nx * kTile, nz * kTile, scenegraph, land);
                        return;
                    }
                }
            };
            const int x = t.x * kTile, z = t.z * kTile;
            edge(x, z, 0, 1, t.x - 1, t.z);
            edge(x + kTile - 1, z, 0, 1, t.x + 1, t.z);
            edge(x, z, 1, 0, t.x, t.z - 1);
            edge(x, z + kTile - 1, 1, 0, t.x, t.z + 1);
        }
        g_awake.clear();
        for (int n = 0; n < kTiles * kTiles; ++n) {
            if (g_tiles[n].awake) {
                g_awake.push_back(n);
            }
        }
        if (g_awake.empty()) {
            break;
        }
        Step();
        if (++g_steps % 4 == 0) {
            Drift(kStep * 4.0f);
        }
        for (int n : g_awake) {
            Tile& t = g_tiles[n];
            if (t.rests > 0.5f) {
                Quiet(t);
                t.awake = false;
                t.send = true;
            }
        }
    }
    g_any = false;
    for (const Tile& t : g_tiles) {
        g_any = g_any || t.awake || t.trails;
    }
    Send();
    Textures::Instance()->bindTexture(g_map, TEX_WATER_NEAR);
    Textures::Instance()->PinUnit(TEX_WATER_NEAR, true);
}

void ClearNear() {
    if (g_ready) {
        Textures::Instance()->PinUnit(TEX_WATER_NEAR, false);
    }
    g_map.clear();
    g_ready = g_any = g_puddles = false;
    g_hits.clear();
    g_thrown.clear();
    g_wait.clear();
    g_touched.clear();
    g_touched_to.clear();
    g_awake.clear();
    g_due = 0.0f;
}

const std::vector<Thrown>& ThrownUp() { return g_thrown; }

bool Stirred(float x, float z, vec3* to) {
    const int cx = Down(x / kPlace), cz = Down(z / kPlace);
    const Tile& t = Of(cx, cz);
    if (!g_ready || !t.known || !t.wet || t.x != cx >> 5 || t.z != cz >> 5) {
        return false;
    }
    const size_t i = Index(cx, cz);
    *to = t.awake ? vec3(g_h[i], g_u[i], g_v[i]) : vec3(0.0f, 0.0f, 0.0f);
    return g_deep[i] > 0.0f;
}

vec4 Near() { return vec4(1.0f / (kAcross * kPlace), g_x, g_z, g_any ? kAcross * kPlace * 0.5f - 0.6f : 0.0f); }

void Splash(const vec3& at, const vec3& way, float size) {
    if (g_hits.size() < 32 && size > 0.0f) {
        g_hits.push_back({at, way, std::min(size, 2.0f)});
    }
}

namespace {

// What a body is lifted and slowed by, `round` its half height. Metal: 0
void Float(BulletObject* body, float round, float light, float seconds) {
    const vec3 at = body->GetPosition();
    Spot spot;
    if (!At(at[0], at[2], &spot) || at[1] - round > spot.level + 0.4f || at[1] < spot.level - spot.depth - 1.0f) {
        return;
    }
    const float level = spot.level + Wave(at[0], at[2]), in = std::max(0.0f, std::min(1.0f, (level - at[1] + round) / (2.0f * round)));
    if (in <= 0.0f || (IceTop(at[0], at[2]) > kNone && at[1] > spot.level)) {
        return;
    }
    const vec3 way = body->GetLinearVelocity();
    const float slows = 1.0f - std::exp(-seconds * in * (light > 0.0f ? 2.2f + 0.7f * length(way) : 1.2f + 0.3f * length(way)));
    vec3 to(spot.flow[0], light > 0.0f ? 0.0f : way[1] * 0.4f, spot.flow[1]);
    body->AddLinearVelocity((to - way) * slows + vec3(0.0f, 9.81f * light * in * seconds, 0.0f));
    body->SetAngularVelocity(body->GetAngularVelocity() * std::exp(-seconds * in * 2.0f));
}

float Lightness(const std::string& what) {
    for (const char* wood : {"staff", "stick", "branch", "log", "wood", "bow", "torch", "spear", "club", "oar", "plank", "bottle", "barrel"}) {
        if (what.find(wood) != std::string::npos) {
            return 1.45f;
        }
    }
    return 0.0f;
}

}  // namespace

void Tick(SceneGraph* scenegraph, float seconds) {
    if (!g_lake.any || seconds <= 0.0f) {
        return;
    }
    PROFILER_ZONE(g_profiler_ctx, "Water: what floats");
    for (Object* object : scenegraph->movement_objects_) {
        MovementObject* mo = (MovementObject*)object;
        RiggedObject* ro = mo->rigged_object();
        if (!mo->enabled_ || ro == NULL || ro->animated) {
            continue;
        }
        for (PhysicsBone& bone : ro->skeleton().physics_bones) {
            if (bone.bullet_object != NULL && bone.bullet_object->body != NULL && bone.bullet_object->IsActive()) {
                Float(bone.bullet_object, 0.09f, 1.14f, seconds);
            }
        }
    }
    for (Object* object : scenegraph->item_objects_) {
        ItemObject* io = (ItemObject*)object;
        BulletObject* body = io->FreeBody();
        if (body == NULL || body->body == NULL || !body->IsActive()) {
            continue;
        }
        Float(body, 0.04f, Lightness(io->obj_file), seconds);
    }
}

namespace {

bool ASWaterAt(const vec3& at, float& level, float& depth, float& shore, vec3& flow) {
    Spot s;
    if (!At(at[0], at[2], &s)) {
        return false;
    }
    level = s.level;
    depth = s.depth;
    shore = s.shore;
    // (who wades is only nudged by a river, however fast it runs)
    const float l = length(s.flow), most = s.brook ? l : std::min(l, 0.15f);
    flow = vec3(s.flow[0], 0.0f, s.flow[1]) * (l > 0.001f ? most / l : 0.0f);
    return true;
}
float ASWave(const vec3& at) { return Wave(at[0], at[2]); }
float ASIce(const vec3& at) { return IceTop(at[0], at[2]) > kNone ? Ice(at[0], at[2]) : 0.0f; }
float ASIceTop(const vec3& at) { return IceTop(at[0], at[2]); }
vec3 ASShore(const vec3& at) {
    const vec2 way = ToShore(at[0], at[2]);
    return vec3(way[0], 0.0f, way[1]);
}
void ASSplash(const vec3& at, const vec3& way, float size) { Splash(at, way, size); }
bool ASAny() { return Any(); }

}  // namespace

void Register(ASContext* context) {
    context->RegisterGlobalFunction("bool NaturalWaterAny()", asFUNCTION(ASAny), asCALL_CDECL);
    context->RegisterGlobalFunction("bool NaturalWaterAt(const vec3 &in position, float &out level, float &out depth, float &out shore, vec3 &out flow)", asFUNCTION(ASWaterAt), asCALL_CDECL,
                                    "Water of our own maps over or under a place: its still surface, how deep it is, how far the bank is, the current");
    context->RegisterGlobalFunction("float NaturalWaterWave(const vec3 &in position)", asFUNCTION(ASWave), asCALL_CDECL, "How high the wind's waves stand there just now");
    context->RegisterGlobalFunction("float NaturalWaterIce(const vec3 &in position)", asFUNCTION(ASIce), asCALL_CDECL, "How thick the ice is, 0 where it carries nobody");
    context->RegisterGlobalFunction("float NaturalWaterIceTop(const vec3 &in position)", asFUNCTION(ASIceTop), asCALL_CDECL);
    context->RegisterGlobalFunction("vec3 NaturalWaterShore(const vec3 &in position)", asFUNCTION(ASShore), asCALL_CDECL, "Which way the bank is");
    context->RegisterGlobalFunction("void NaturalWaterSplash(const vec3 &in position, const vec3 &in velocity, float size)", asFUNCTION(ASSplash), asCALL_CDECL);
}

}  // namespace Water
