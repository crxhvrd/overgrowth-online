// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
#include "meadow.h"
#include "bodyparts.h"

#include <Graphics/graphics.h>
#include <Graphics/textures.h>
#include <Internal/profiler.h>
#include <Internal/timer.h>
#include <Main/scenegraph.h>
#include <Math/vec2math.h>
#include <Physics/bulletworld.h>
#include <Weather/gusts.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>

extern Timer game_timer;

namespace {

const int kTile = 32;             // places across a tile; tiles nobody was at are asleep
const int kTiles = 16;
const int kSide = kTile * kTiles;
const float kPlace = 0.10f;       // metres
const float kReach = 24.0f;       // characters farther from the eye than this don't matter
const float kTall = 0.60f;        // the grass: what is higher than this doesn't touch it
const float kMost = 1.50f;        // radians: flat on the ground
const float kStiff = 95.0f;       // the spring, 1 / s2: some one and a half swings a second
const float kDrag = 3.4f;         // ... and how fast it comes to rest, 1 / s

struct Blade {
    vec2 bend, speed, rest;       // (rest: what it was trodden to; it gets up from there slowly)
};

struct Tile {
    int x = 1 << 30, z = 1 << 30; // which of the world's
    bool awake = false, slow = false, send = false;
    float waits = 0.0f;           // (a slow one is moved on every few frames)
};

std::vector<Blade> g_blades;
std::vector<vec2> g_before;       // each one's bend a frame ago (motion vectors)
std::vector<float> g_own;         // how unlike the others each place of a tile is, 0..1
Tile g_tiles[kTiles * kTiles];
TextureRef g_map;
vec3 g_eye;
float g_time = -1.0f;
bool g_any = false;
std::atomic<float> g_asked{-1000.0f};  // when grass was last drawn: without any there is nothing to push over
bool g_drawn = false;             // (is the map made?)

int Down(float x) { return (int)std::floor(x); }

float Smooth(float from, float to, float x) {
    x = std::max(0.0f, std::min(1.0f, (x - from) / (to - from)));
    return x * x * (3.0f - 2.0f * x);
}

size_t Index(int x, int z) { return (size_t)(z & (kSide - 1)) * kSide + (x & (kSide - 1)); }

// The tile of a place, awake; none if it isn't one about the eye
Tile* Wake(int x, int z) {
    const int tx = x >> 5, tz = z >> 5;
    Tile& t = g_tiles[(tz & (kTiles - 1)) * kTiles + (tx & (kTiles - 1))];
    if (t.x != tx || t.z != tz) {
        return NULL;
    }
    t.awake = true;
    t.slow = false;
    return &t;
}

void Lay(Tile& t) {
    for (int z = 0; z < kTile; ++z) {
        const size_t row = Index(t.x * kTile, t.z * kTile + z);
        std::fill(g_blades.begin() + row, g_blades.begin() + row + kTile, Blade());
        std::fill(g_before.begin() + row, g_before.begin() + row + kTile, vec2(0.0f));
    }
}

// The field goes along with the eye
void Follow(const vec3& eye) {
    const int x0 = (Down(eye[0] / kPlace) >> 5) - kTiles / 2, z0 = (Down(eye[2] / kPlace) >> 5) - kTiles / 2;
    for (int z = z0; z < z0 + kTiles; ++z) {
        for (int x = x0; x < x0 + kTiles; ++x) {
            Tile& t = g_tiles[(z & (kTiles - 1)) * kTiles + (x & (kTiles - 1))];
            if (t.x == x && t.z == z) {
                continue;
            }
            const bool had = t.awake || t.send;
            t.x = x;
            t.z = z;
            t.awake = t.slow = false;
            t.send = had;
            if (had) {
                Lay(t);
            }
        }
    }
}

// A part of a body, `round` about the line from `a` to `b`, its middle `a[1]`, `b[1]` over the ground there: no blade stands in it. One
// beside its middle leans out of it, one under it goes down, and gets some of its speed
void Contact(const vec3& a, const vec3& b, float round, float thick, const vec3& way, float seconds) {
    const float reach = round + 0.17f;  // (a tuft is some 30 cm wide)
    const int x0 = Down((std::min(a[0], b[0]) - reach) / kPlace), x1 = Down((std::max(a[0], b[0]) + reach) / kPlace);
    const int z0 = Down((std::min(a[2], b[2]) - reach) / kPlace), z1 = Down((std::max(a[2], b[2]) + reach) / kPlace);
    const float ux = b[0] - a[0], uz = b[2] - a[2], len = ux * ux + uz * uz;
    const vec2 going(way[0], way[2]);
    const float fast = length(going);
    for (int z = z0; z <= z1; ++z) {
        for (int x = x0; x <= x1; ++x) {
            const float px = (x + 0.5f) * kPlace - a[0], pz = (z + 0.5f) * kPlace - a[2];
            const float t = len > 1e-6f ? std::max(0.0f, std::min(1.0f, (px * ux + pz * uz) / len)) : 0.0f;
            const vec2 out(px - ux * t, pz - uz * t);
            const float off = length(out), middle = std::max(0.0f, a[1] + (b[1] - a[1]) * t), low = middle - thick;
            if (off > reach || low > kTall || !Wake(x, z)) {
                continue;
            }
            Blade& blade = g_blades[Index(x, z)];
            // (beside it: as far over as it takes to be out of it at that height; under it: down to its underside)
            float to = std::atan2(reach - off, std::max(0.07f, middle));
            const float under = kMost * Smooth(reach, round * 0.8f, off) * (1.0f - Smooth(0.05f, kTall, low));
            to = std::min(kMost, std::max(to, under));
            vec2 dir = off > 0.01f ? out / off : vec2(0.0f);
            dir += going * (0.45f / std::max(1.0f, fast * 0.5f));  // (carried along)
            const float l = length(dir);
            dir = l > 0.05f ? dir / l : (length(blade.bend) > 0.05f ? blade.bend / length(blade.bend) : vec2(1.0f, 0.0f));
            const float is = dot(blade.bend, dir);
            if (is < to) {
                blade.bend += dir * (to - is);
                const float hit = std::min(13.0f, 0.55f * fast / std::max(0.15f, middle)), has = dot(blade.speed, dir);
                if (has < hit) {
                    blade.speed += dir * (hit - has);
                }
            }
            const float flat = Smooth(0.95f, 1.40f, to);
            if (flat > 0.0f) {
                blade.rest += (blade.bend - blade.rest) * std::min(1.0f, seconds * 14.0f * flat);
            }
        }
    }
}

// The air a body takes with it, and what it pushes out as it comes down
void Wake(const vec3& at, const vec3& way, float over, float seconds) {
    const vec2 going(way[0], way[2]);
    const float fast = length(going), falls = std::max(0.0f, -way[1] - 2.5f) * (1.0f - Smooth(0.6f, 1.6f, over));
    const float pull = std::max(0.0f, fast - 2.0f) * (1.0f - Smooth(0.7f, 1.5f, over));
    if (pull <= 0.0f && falls <= 0.0f) {
        return;
    }
    const float reach = falls > 0.0f ? 1.6f : 1.2f;
    const int x0 = Down((at[0] - reach) / kPlace), x1 = Down((at[0] + reach) / kPlace), z0 = Down((at[2] - reach) / kPlace), z1 = Down((at[2] + reach) / kPlace);
    for (int z = z0; z <= z1; ++z) {
        for (int x = x0; x <= x1; ++x) {
            const vec2 out((x + 0.5f) * kPlace - at[0], (z + 0.5f) * kPlace - at[2]);
            const float off = length(out), near_it = 1.0f - off / reach;
            if (near_it <= 0.0f || !Wake(x, z)) {
                continue;
            }
            Blade& blade = g_blades[Index(x, z)];
            blade.speed += (going * (pull / std::max(0.1f, fast) * 9.0f) + out * (falls * 14.0f / std::max(0.15f, off))) * (near_it * seconds);
        }
    }
}

// The whirls that run over it (gusts.h) lay it round and round
void Twist(float seconds) {
    for (const Weather::Whirl& w : Weather::Whirls()) {
        if (distance_squared(w.at, g_eye) > kReach * kReach) {
            continue;
        }
        const float reach = 2.2f * w.round;
        for (int z = Down((w.at[2] - reach) / kPlace); z <= Down((w.at[2] + reach) / kPlace); ++z) {
            for (int x = Down((w.at[0] - reach) / kPlace); x <= Down((w.at[0] + reach) / kPlace); ++x) {
                float hold = 0.0f;
                const vec3 blows = Weather::InWhirls(vec3((x + 0.5f) * kPlace, w.at[1] + 0.2f, (z + 0.5f) * kPlace), &hold);
                if (hold > 0.05f && Wake(x, z)) {
                    g_blades[Index(x, z)].speed += vec2(blows[0], blows[2]) * (15.0f * seconds);
                }
            }
        }
    }
}

void Bodies(SceneGraph* scenegraph, const vec3& eye, float seconds) {
    for (Object* o : scenegraph->movement_objects_) {
        MovementObject* mo = (MovementObject*)o;
        if (distance_squared(mo->position, eye) > kReach * kReach || !mo->visible || mo->rigged_object() == NULL) {
            continue;
        }
        // (the ground under it as a plane)
        vec3 ground, up(0.0f, 1.0f, 0.0f);
        const vec3 at = mo->position;
        if (scenegraph->bullet_world_->CheckRayCollision(at + vec3(0.0f, 0.3f, 0.0f), at - vec3(0.0f, 2.6f, 0.0f), &ground, &up) == NULL) {
            continue;
        }
        if (up[1] < 0.0f) {
            up = up * -1.0f;
        }
        if (up[1] < 0.45f) {
            up = vec3(0.0f, 1.0f, 0.0f);
        }
        const auto over = [&](const vec3& p) { return p[1] - ground[1] + ((p[0] - ground[0]) * up[0] + (p[2] - ground[2]) * up[2]) / up[1]; };
        Wake(at, mo->velocity, over(at) - 1.0f, seconds);
        Weather::EachBodyPart(mo, [&](vec3 a, vec3 b, float wide, float thick, const vec3& way) {
            a[1] = over(a);
            b[1] = over(b);
            if (std::min(a[1], b[1]) - thick < kTall) {
                Contact(a, b, wide, thick, way, seconds);
            }
        });
    }
}

void Swing(Tile& t, float seconds) {
    t.waits += seconds;
    if (t.slow && t.waits < 0.12f) {
        return;
    }
    const float passed = std::min(0.25f, t.waits);
    t.waits = 0.0f;
    const int steps = std::max(1, (int)std::ceil(passed / 0.0125f));
    const float dt = passed / steps;
    float moves = 0.0f, most = 0.0f;
    for (int z = 0; z < kTile; ++z) {
        const size_t row = Index(t.x * kTile, t.z * kTile + z);
        for (int x = 0; x < kTile; ++x) {
            Blade& b = g_blades[row + x];
            const float own = g_own[z * kTile + x];
            b.rest *= std::exp(-passed / (7.0f + 16.0f * own));
            // (they hang together: each is drawn along by those about it)
            vec2 about(0.0f);
            if (x > 0 && z > 0 && x < kTile - 1 && z < kTile - 1) {
                about = (g_blades[row + x - 1].bend + g_blades[row + x + 1].bend + g_blades[row + x - kSide].bend + g_blades[row + x + kSide].bend) * 0.25f - b.bend;
            }
            const float stiff = kStiff * (0.65f + 0.7f * own), drag = kDrag * (0.8f + 0.5f * own);
            for (int i = 0; i < steps; ++i) {
                b.speed += ((b.rest - b.bend) * stiff + about * 22.0f - b.speed * drag) * dt;
                b.bend += b.speed * dt;
            }
            const float l = length(b.bend);
            if (l > kMost) {
                b.bend *= kMost / l;
                b.speed *= 0.5f;
            }
            moves = std::max(moves, std::max(std::fabs(b.speed[0]), std::fabs(b.speed[1])));
            most = std::max(most, l);
        }
    }
    t.slow = moves < 0.06f;
    t.send = true;
    if (most < 0.006f && moves < 0.02f) {
        Lay(t);
        t.awake = false;
    }
}

void Send() {
    Textures* textures = Textures::Instance();
    if (!g_drawn) {
        g_map = textures->makeRectangularTexture(kSide, kSide, GL_RGBA32F, GL_RGBA);
        for (GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) {
            textures->SetSamplingParameter(g_map, wrap, GL_REPEAT);
        }
        textures->SetSamplingParameter(g_map, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        textures->SetSamplingParameter(g_map, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        textures->SetTextureName(g_map, "Weather::Meadow");
        std::vector<float> none((size_t)kSide * kSide * 4, 0.0f);
        textures->UpdatePart(g_map, 0, 0, kSide, kSide, none.data());
        g_drawn = true;
    }
    float data[kTile * kTile * 4];
    for (Tile& t : g_tiles) {
        if (!t.send) {
            continue;
        }
        bool still = true;
        float* d = data;
        for (int z = 0; z < kTile; ++z) {
            const size_t row = Index(t.x * kTile, t.z * kTile + z);
            for (int x = 0; x < kTile; ++x, d += 4) {
                const vec2 now = g_blades[row + x].bend;
                vec2& before = g_before[row + x];
                d[0] = now[0];
                d[1] = now[1];
                d[2] = before[0];
                d[3] = before[1];
                still = still && now[0] == before[0] && now[1] == before[1];
                before = now;
            }
        }
        textures->UpdatePart(g_map, (t.x & (kTiles - 1)) * kTile, (t.z & (kTiles - 1)) * kTile, kTile, kTile, data);
        t.send = !still;  // (once more, so that it isn't said to move still)
    }
    textures->bindTexture(g_map, TEX_MEADOW);
    textures->PinUnit(TEX_MEADOW, true);
}

}  // namespace

namespace Weather {

void UpdateMeadow(SceneGraph* scenegraph, const vec3& eye) {
    const float now = game_timer.GetRenderTime();
    const float passed = g_time < 0.0f || now < g_time ? 0.0f : std::min(0.1f, now - g_time);
    g_time = now;
    PROFILER_ZONE(g_profiler_ctx, "Grass pushed over");
    if (g_blades.empty()) {
        g_blades.resize((size_t)kSide * kSide);
        g_before.resize((size_t)kSide * kSide, vec2(0.0f));
        g_own.resize(kTile * kTile);
        unsigned h = 0x9E3779B1u;
        for (float& own : g_own) {
            h = h * 1664525u + 1013904223u;
            own = (float)(h >> 8) / 16777215.0f;
        }
    }
    g_eye = eye;
    Follow(eye);
    if (g_asked > now) {
        g_asked = now;  // (another level's time)
    }
    if (now - g_asked > 1.0f) {
        for (Tile& t : g_tiles) {
            if (t.awake) {
                Lay(t);
                t.awake = t.slow = false;
                t.send = true;
            }
        }
    } else if (passed > 0.0f) {
        Bodies(scenegraph, eye, passed);
        Twist(passed);
        for (Tile& t : g_tiles) {
            if (t.awake) {
                Swing(t, passed);
            }
        }
    }
    Send();
    g_any = false;
    for (const Tile& t : g_tiles) {
        g_any = g_any || t.awake || t.send;
    }
}

void ClearMeadow() {
    if (g_drawn) {
        Textures::Instance()->PinUnit(TEX_MEADOW, false);
    }
    g_map = TextureRef();
    g_drawn = g_any = false;
    g_blades.clear();
    g_before.clear();
    for (Tile& t : g_tiles) {
        t = Tile();
    }
    g_time = -1.0f;
    g_asked = -1000.0f;
}

vec4 Meadow() {
    g_asked = g_time;
    return vec4(1.0f / (kSide * kPlace), g_eye[0], g_eye[2], g_any ? 1.0f : 0.0f);
}

vec2 Pushed(float x, float z) {
    const float off = std::max(std::fabs(x - g_eye[0]), std::fabs(z - g_eye[2]));
    if (!g_any || off > 22.0f) {
        return vec2(0.0f);
    }
    // (as the texture is read, between its places)
    const float fx = x / kPlace - 0.5f, fz = z / kPlace - 0.5f;
    const int cx = Down(fx), cz = Down(fz);
    const float a = fx - cx, b = fz - cz;
    const vec2 bend = (g_blades[Index(cx, cz)].bend * (1.0f - a) + g_blades[Index(cx + 1, cz)].bend * a) * (1.0f - b) +
                      (g_blades[Index(cx, cz + 1)].bend * (1.0f - a) + g_blades[Index(cx + 1, cz + 1)].bend * a) * b;
    return bend * (1.0f - Smooth(19.0f, 22.0f, off));
}

}  // namespace Weather
