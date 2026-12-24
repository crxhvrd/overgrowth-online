// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: ice on the lakes in winter. It grows from the banks inwards; where there is a current, and in the middle of a wide lake, it
// stays thin or doesn't come at all. It carries who walks on it, and breaks under who comes down hard
#include "inside.h"

#include <Graphics/model.h>
#include <Internal/profiler.h>
#include <Main/scenegraph.h>
#include <Math/quaternions.h>
#include <Math/vec2math.h>
#include <Math/vec3math.h>
#include <Objects/envobject.h>
#include <Objects/movementobject.h>
#include <Physics/bulletobject.h>
#include <Physics/bulletworld.h>
#include <Weather/air.h>

#include <map>
#include <memory>

namespace Water {

namespace {

const int kPart = 16;             // metres: a part of it to stand on
const float kNearBy = 26.0f;      // ... made about each of the characters
const float kTopOver = 0.015f;

struct Part {
    Model mesh;                   // (the physics reads it where it is)
    BulletObject* body = NULL;
    int state = -1;
    bool wanted = false;
};
std::map<std::pair<int, int>, std::unique_ptr<Part>> g_parts;
struct Hole {
    vec3 at;
    float wide, age;
};
std::vector<Hole> g_holes;
std::map<int, float> g_falls;     // how fast each one came down a frame ago
float g_cold = 0.0f, g_told = 0.0f, g_age = 0.0f;
int g_state = 0;
bool g_moves = false;
BulletWorld* g_world = NULL;

float Thick(float x, float z, float shore, const vec2& flow) {
    const float grown = 0.24f * std::max(0.0f, std::min(1.0f, g_cold * 1.75f - std::max(0.0f, shore) / 55.0f));
    const float patches = 0.72f + 0.56f * Weather::Noise(x * 0.11f + 40.0f, z * 0.11f);
    return grown * patches * (1.0f - Smooth(0.10f, 0.32f, length(flow)));
}

bool Place(float x, float z, size_t* i) {
    if (!g_lake.open || g_lake.sea || g_cold <= 0.0f) {
        return false;
    }
    const int px = Down((x - g_lake.from) / g_lake.place), pz = Down((z - g_lake.from) / g_lake.place);
    if (px < 0 || pz < 0 || px >= kSide || pz >= kSide) {
        return false;
    }
    *i = (size_t)pz * kSide + px;
    return g_lake.level[*i] > kNone;
}

void Drop(Part& part) {
    if (part.body != NULL && g_world != NULL) {
        g_world->RemoveStaticObject(&part.body);
    }
    part.body = NULL;
}

void Lay(Part& part, int px, int pz, EnvObject* water) {
    Drop(part);
    part.state = g_state;
    part.mesh.vertices.clear();
    part.mesh.faces.clear();
    for (int z = 0; z < kPart; ++z) {
        for (int x = 0; x < kPart; ++x) {
            const float wx = (float)(px * kPart + x), wz = (float)(pz * kPart + z), top = IceTop(wx + 0.5f, wz + 0.5f);
            if (top <= kNone) {
                continue;
            }
            const unsigned first = (unsigned)part.mesh.vertices.size() / 3;
            for (int k = 0; k < 4; ++k) {
                part.mesh.vertices.push_back(wx + (k & 1));
                part.mesh.vertices.push_back(top);
                part.mesh.vertices.push_back(wz + (k >> 1));
            }
            for (unsigned i : {0u, 2u, 1u, 1u, 2u, 3u}) {
                part.mesh.faces.push_back(first + i);
            }
        }
    }
    if (part.mesh.faces.empty()) {
        return;
    }
    part.body = g_world->CreateStaticMesh(&part.mesh, -1, BW_NO_FLAGS);
    if (part.body != NULL) {
        part.body->owner_object = water;
        part.body->SetTransform(vec3(0.0f), Mat4FromQuaternion(quaternion()), vec3(1.0f));
        part.body->UpdateTransform();
        part.body->UpdateTransform();
        g_world->UpdateSingleAABB(part.body);
    }
}

}  // namespace

float Cold() { return g_lake.sea ? 0.0f : g_cold; }
int IceState() { return g_state; }
bool IceMoves() { return g_moves; }

int Holes(vec4* to) {
    int n = 0;
    for (const Hole& h : g_holes) {
        to[n++] = vec4(h.at[0], h.at[2], h.wide, Smooth(100.0f, 60.0f, h.age));
    }
    return n;
}

float Ice(float x, float z) {
    size_t i;
    if (!Place(x, z, &i)) {
        return 0.0f;
    }
    for (const Hole& h : g_holes) {
        const float dx = x - h.at[0], dz = z - h.at[2];
        if (dx * dx + dz * dz < h.wide * h.wide) {
            return 0.0f;
        }
    }
    return Thick(x, z, g_lake.shore[i], g_lake.flow[i]);
}

float IceTop(float x, float z) {
    size_t i;
    if (!Place(x, z, &i) || Ice(x, z) < kCarries) {
        return kNone;
    }
    return g_lake.level[i] + kTopOver;
}

void UpdateIce(SceneGraph* scenegraph, const vec3& eye, float seconds) {
    const Weather::Air& air = Weather::Now();
    g_age += seconds;
    // (a part of the season as the snow is; quick enough to be seen to grow)
    const float to = air.winter ? 1.0f : 0.0f, was_cold = g_cold;
    if (g_age < 6.0f) {
        g_cold = to;
    } else {
        g_cold += std::max(-seconds / 80.0f, std::min(seconds / 120.0f, to - g_cold));
    }
    g_moves = g_cold != was_cold && g_lake.open && !g_lake.sea;
    // (who asks makes his maps anew: only for a lake that freezes. Without one they did so every three seconds after each change of the season)
    if (g_lake.open && !g_lake.sea && (std::fabs(g_cold - g_told) > 0.04f || (g_cold != g_told && (g_cold == 0.0f || g_cold == 1.0f)))) {
        g_told = g_cold;
        ++g_state;
    }
    g_world = scenegraph->bullet_world_;
    if ((g_cold <= 0.0f && g_parts.empty()) || !g_lake.open || g_lake.sea) {
        return;
    }
    PROFILER_ZONE(g_profiler_ctx, "Water: ice");
    EnvObject* water = NULL;
    for (EnvObject* eo : scenegraph->visible_static_meshes_) {
        if (eo->transparent && eo->ofr->shader_name.find("#WATER") != std::string::npos) {
            water = eo;
            break;
        }
    }
    for (size_t i = 0; i < g_holes.size();) {
        g_holes[i].age += seconds;
        if (g_holes[i].age > 100.0f) {
            g_holes.erase(g_holes.begin() + i);
            ++g_state;
        } else {
            ++i;
        }
    }
    // Who comes down hard goes through
    for (Object* object : scenegraph->movement_objects_) {
        const MovementObject* mo = (const MovementObject*)object;
        float& was = g_falls[object->GetID()];
        const float now = -mo->velocity[1], top = IceTop(mo->position[0], mo->position[2]);
        if (mo->enabled_ && top > kNone && std::fabs(mo->position[1] - top) < 1.3f) {
            const float hard = was - std::max(0.0f, now), thick = Ice(mo->position[0], mo->position[2]);
            if (hard > 3.5f && thick < 0.022f * hard) {
                if (g_holes.size() >= 16) {
                    g_holes.erase(g_holes.begin());
                }
                const vec3 at(mo->position[0], top, mo->position[2]);
                g_holes.push_back({at, 1.25f + 0.07f * hard, 0.0f});
                ++g_state;
                Splash(at, vec3(0.0f, -hard, 0.0f), 1.5f);
            }
        }
        was = now;
    }
    for (auto& p : g_parts) {
        p.second->wanted = false;
    }
    if (g_cold > 0.0f && water != NULL) {
        int laid = 0;
        for (Object* object : scenegraph->movement_objects_) {
            const MovementObject* mo = (const MovementObject*)object;
            if (!mo->enabled_) {
                continue;
            }
            const vec3& at = mo->position;
            for (int z = Down((at[2] - kNearBy) / kPart); z <= Down((at[2] + kNearBy) / kPart); ++z) {
                for (int x = Down((at[0] - kNearBy) / kPart); x <= Down((at[0] + kNearBy) / kPart); ++x) {
                    std::unique_ptr<Part>& part = g_parts[std::make_pair(x, z)];
                    if (part == NULL) {
                        part.reset(new Part());
                    }
                    part->wanted = true;
                    // (one that is there already can wait a frame or two)
                    if (part->state != g_state && laid < (part->state < 0 ? 24 : 1)) {
                        ++laid;
                        Lay(*part, x, z, water);
                    }
                }
            }
        }
    }
    for (auto p = g_parts.begin(); p != g_parts.end();) {
        if (!p->second->wanted) {
            Drop(*p->second);
            p = g_parts.erase(p);
        } else {
            ++p;
        }
    }
}

void ClearIce() {
    for (auto& p : g_parts) {
        Drop(*p.second);
    }
    g_parts.clear();
    g_holes.clear();
    g_falls.clear();
    g_cold = g_told = g_age = 0.0f;
    g_moves = false;
    ++g_state;
    g_world = NULL;
}

// (for the map the shaders read: also beside the water, and without the holes)
float IceAbout(float x, float z) {
    size_t i;
    return Place(x, z, &i) ? Thick(x, z, g_lake.shore[i], g_lake.flow[i]) : 0.0f;
}

}  // namespace Water
