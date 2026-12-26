// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
#include "onbody.h"
#include "air.h"
#include "bodyparts.h"
#include "falling.h"
#include "snow.h"

#include <Graphics/model.h>
#include <Graphics/shaders.h>
#include <Internal/config.h>
#include <Internal/profiler.h>
#include <Graphics/sky.h>
#include <Main/scenegraph.h>
#include <Objects/terrainobject.h>
#include <Water/water.h>

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace {

const float kSeen = 60.0f;  // metres: further off nothing changes

std::unordered_map<int, Weather::OnBody> g_bodies;
unsigned g_frame = 0, g_picks = 1;

float Pick() {
    g_picks = g_picks * 1664525u + 1013904223u;
    return ((g_picks >> 8) & 0xFFFFFF) / 16777216.0f;
}

float Clamp(float x) { return std::max(0.0f, std::min(1.0f, x)); }

// What of the ground at a place comes off on a body: dry sand, mud
struct Soil {
    float sand = 0.0f, mud = 0.0f;
    vec3 color = vec3(0.0f);  // (the sand's)
};

Soil SoilAt(const SceneGraph* scenegraph, const SnowGround& snow, const vec3& at) {
    Soil s;
    const TerrainObject* land = scenegraph->terrain_object_;
    if (land == NULL || land->terrain_info().minimal || !snow.HasLand()) {
        return s;
    }
    const Terrain& terrain = land->terrain_;
    const std::vector<DetailMapInfo>& layers = terrain.detail_maps_info;
    if (!terrain.weight_bitmap.valid() || !terrain.color_bitmap.valid() || layers.size() < 4) {
        return s;
    }
    const float u = at[0] / terrain.Wide() + 0.5f, v = at[2] / terrain.Wide() + 0.5f;
    if (u <= 0.0f || v <= 0.0f || u >= 1.0f || v >= 1.0f) {
        return s;
    }
    const vec3 w = Terrain::MapColor(terrain.weight_bitmap, u, v).xyz();
    s.color = Terrain::MapColor(terrain.color_bitmap, u, v).xyz();
    for (int k = 0; k < 3; ++k) {
        s.color[k] = std::pow(s.color[k], 2.2f);
    }
    const float much[4] = {w[0], w[1], w[2], std::max(0.0f, 1.0f - w[0] - w[1] - w[2])};
    float earth = 0.0f;
    for (int i = 0; i < 4; ++i) {
        const std::string& of = layers[i].materialpath;
        const auto is = [&](const char* name) { return of.find(name) != std::string::npos; };
        if (is("sand")) {
            // (a generated map's trails are of that layer too, but dark: earth)
            const float pale = Clamp((s.color[0] - 0.16f) / 0.10f);
            s.sand += much[i] * pale;
            earth += much[i] * (1.0f - pale);
        } else if (is("dirt") || is("mud")) {
            earth += much[i] * 0.85f;
        } else if (is("gravel")) {
            earth += much[i] * 0.75f;
        } else if (is("grass")) {
            earth += much[i] * 0.35f;
        }
    }
    // (earth is mud where it is wet: from rain, or by the water)
    const float water = Water::Still(at[0], at[2]), over = snow.Land(at[0], at[2]) - water;
    const float bank = water > -9000.0f && over < 0.5f ? Clamp((0.50f - over) / 0.35f) : 0.0f;
    const Weather::Air& air = Weather::Now();
    s.mud = Clamp(earth * std::max(0.9f * bank, Clamp(air.wet * 1.1f - 0.15f) * (0.75f + 0.25f * air.puddles)));
    s.sand = Clamp(s.sand);
    return s;
}

struct Part {
    size_t bone;
    vec3 a, b, way;
    float thick;
};

}  // namespace

namespace Weather {

bool OwnPuffs(const SceneGraph* scenegraph, const vec3& at) {
    if (scenegraph->sky == NULL) {
        return false;
    }
    const SnowGround& snow = scenegraph->sky->snow;
    return scenegraph->sky->sand.Gives(at) || snow.Deep(at) > 0.04f || SoilAt(scenegraph, snow, at).mud > 0.25f;
}

void UpdateBodies(SceneGraph* scenegraph, Falling& falling, const SnowGround& snow, const vec3& eye, float seconds) {
    if (seconds <= 0.0f) {
        return;
    }
    PROFILER_ZONE(g_profiler_ctx, "Weather on characters");
    const Air& air = Now();
    ++g_frame;
    static std::vector<Part> parts;
    for (Object* o : scenegraph->movement_objects_) {
        MovementObject* mo = (MovementObject*)o;
        if (mo->rigged_object() == NULL || distance_squared(mo->position, eye) > kSeen * kSeen) {
            continue;
        }
        const bool fresh = g_bodies.find(mo->GetID()) == g_bodies.end();
        OnBody& body = g_bodies[mo->GetID()];
        body.seen = g_frame;
        body.known += seconds;
        parts.clear();
        float speed = 0.0f, top = mo->position[1];
        EachBodyBone(mo, [&](size_t bone, const vec3& a, const vec3& b, float wide, float thick, const vec3& way) {
            parts.push_back({bone, a, b, way, thick});
            speed += length(way);
            top = std::max(top, std::max(a[1], b[1]));
        });
        if (parts.empty()) {
            continue;
        }
        speed = std::min(12.0f, speed / parts.size());
        // What is over it
        const float cell = Falling::CellSize();
        float solid, keeps, open = body.open;
        bool on_ground = false;
        if (falling.Over((int)std::floor(mo->position[0] / cell), (int)std::floor(mo->position[2] / cell), &solid, &keeps)) {
            open = solid > top + 0.25f ? 0.0f : 1.0f - keeps;
            on_ground = solid > mo->position[1] - 1.6f;
        }
        body.open = fresh ? open : body.open + (open - body.open) * std::min(1.0f, seconds * 3.0f);
        const float rain = air.rain * body.open, falls = air.snow * body.open, shaken = std::max(0.0f, speed - 1.0f);
        body.rained = rain;
        if (fresh) {
            body.soak = 0.7f * Clamp(rain);
            body.snow = 0.25f * Clamp(falls);
        }
        const float warm = falls > 0.02f ? 1.0f / 260.0f : air.deep > 0.3f && body.open > 0.3f ? 1.0f / 110.0f : 1.0f / 40.0f;
        // The parts of it that are in the snow take it on, on the side they came down on or push it with; harder: at once
        const std::vector<mat4>& pose = mo->rigged_object()->display_bone_matrices;
        body.touched.resize(pose.size(), vec4(0.0f, 0.0f, 0.0f, 0.0f));  // (a vec4 of its own accord: w 1)
        body.washed.resize(pose.size(), vec4(0.0f, 0.0f, 0.0f, 0.0f));
        body.sandy.resize(pose.size(), vec4(0.0f, 0.0f, 0.0f, 0.0f));
        body.muddy.resize(pose.size(), vec4(0.0f, 0.0f, 0.0f, 0.0f));
        // (snow keeps it off the ground)
        const Soil soil = air.deep < 0.1f && body.known > 1.0f ? SoilAt(scenegraph, snow, mo->position) : Soil();
        if (soil.sand > 0.2f) {
            body.sand_color += (soil.color - body.sand_color) * std::min(1.0f, seconds * 0.8f);
        }
        float sand = 0.0f, mud = 0.0f, legs_washed = 0.0f;
        bool treads = false;
        int in = 0;
        float held = 0.0f, gone = 0.0f, dripping = 0.0f;
        Water::Spot spot;
        const bool by_water = Water::At(mo->position[0], mo->position[2], &spot) && Water::IceTop(mo->position[0], mo->position[2]) < mo->position[1] - 1.0f;
        for (const Part& p : parts) {
            if (p.bone >= pose.size()) {
                continue;
            }
            vec4& t = body.touched[p.bone];
            vec3 side(t[0], t[1], t[2]);
            const vec3 mid = (p.a + p.b) * 0.5f;
            const float here = snow.Lying(mid[0], mid[2]), low = std::min(p.a[1], p.b[1]) - p.thick, high = std::max(p.a[1], p.b[1]) + p.thick, moves = std::min(10.0f, length(p.way));
            const float down = here - low;
            // (at a level's start the body stands in the ground for a moment before it is put in its place)
            const bool touches = body.known > 1.0f && here > -9000.0f && down > 0.0f && down < SnowGround::kDeepest + 0.25f;
            const float before = t[3];
            if (touches) {
                ++in;
                // (one that stands in it, as a shin does, is in it only at its lower end)
                const float stands = std::fabs(p.b[1] - p.a[1]) / std::max(0.01f, length(p.b - p.a) + 0.01f);
                const float most = 0.66f * Clamp(air.deep * 3.0f) * Clamp(down / 0.05f) * (1.0f + (Clamp(down / (high - low)) - 1.0f) * stands);
                const vec3 way = normalize(vec3(0.0f, -1.0f, 0.0f) + p.way * 0.16f);
                const mat4& m = pose[p.bone];
                vec3 rest;
                for (int k = 0; k < 3; ++k) {
                    rest[k] = m.entries[k * 4] * way[0] + m.entries[k * 4 + 1] * way[1] + m.entries[k * 4 + 2] * way[2];
                }
                rest = normalize(rest);
                const float there = std::max(0.0f, t[3] - length(side)) + std::max(0.0f, dot(side, rest));
                if (there < most) {
                    const float more = (most - there) * (1.0f - std::exp(-seconds * (0.5f + 2.2f * moves)));
                    side += rest * more;
                    t[3] = std::min(t[3] + more, 0.66f + length(side));
                }
            } else {
                const float stays = std::exp(-seconds * (0.055f * std::max(0.0f, moves - 1.0f) + 1.0f / 70.0f + warm));
                side *= stays;
                t[3] *= stays;
                gone += before - t[3];
            }
            t = vec4(side, t[3]);
            held += t[3];
            // Water
            vec4& w = body.washed[p.bone];
            float wet = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
            const float dries = seconds * (1.0f + 0.10f * std::min(6.0f, moves)) / 170.0f, left = rain > 0.05f ? wet : std::max(0.0f, wet - dries);
            if (wet > 0.0f) {
                w = vec4(w[0] * left / wet, w[1] * left / wet, w[2] * left / wet, w[3]);
                wet = left;
            }
            const mat4& m = pose[p.bone];
            float under = 0.0f, splash = 0.0f;  // (how much of it is in water, is reached by some thrown up)
            const vec3 rises(m.entries[1], m.entries[5], m.entries[9]);  // (the world's height, over the model as it stands)
            const float scale = std::max(1e-4f, length(rises));
            const auto wets = [&](float level, float much) {
                const float now = (level - m.entries[13]) / scale;
                // (is more of it under water than was? Both its ends, in the pose it has)
                float more = 0.0f, was = 0.0f;
                for (const vec3& end : {p.a, p.b}) {
                    more += std::max(-p.thick, std::min(p.thick, level - end[1]));
                    vec3 rest;
                    const vec3 off = end - vec3(m.entries[12], m.entries[13], m.entries[14]);
                    for (int k = 0; k < 3; ++k) {
                        rest[k] = (m.entries[k * 4] * off[0] + m.entries[k * 4 + 1] * off[1] + m.entries[k * 4 + 2] * off[2]) / (scale * scale);
                    }
                    was += wet > 0.0f ? std::max(-p.thick, std::min(p.thick, (w[3] - (w[0] * rest[0] + w[1] * rest[1] + w[2] * rest[2]) / wet) * scale)) : -p.thick;
                }
                if (more >= was - 0.02f || (wet < 0.3f && much > wet)) {
                    const vec3 up = rises / scale * std::max(much, more > was + 0.02f ? 0.0f : wet);
                    w = vec4(up, now);
                    wet = length(up);
                } else if (more > 0.6f * was && much > wet) {  // (the old line, wet anew)
                    w = vec4(w[0] / wet * much, w[1] / wet * much, w[2] / wet * much, w[3]);
                    wet = much;
                }
            };
            if (by_water && body.known > 1.0f && low < spot.level + 1.4f) {
                const vec3 mid_at = (p.a + p.b) * 0.5f;
                vec3 stirs(0.0f, 0.0f, 0.0f);
                Water::Stirred(mid_at[0], mid_at[2], &stirs);
                const float level = spot.level + Water::Wave(mid_at[0], mid_at[2]) + Water::Comes(mid_at[0], mid_at[2]) + std::max(-0.05f, std::min(0.15f, stirs[0]));
                if (level > low) {
                    wets(level, 1.0f);
                    under = Clamp((level - low) / std::max(0.02f, high - low));
                }
                legs_washed = std::max(legs_washed, Clamp((level - (mo->position[1] - 1.0f)) / 0.6f));
            }
            // (what is thrown up at him: the parts that it reaches, all of them)
            for (const Water::Thrown& s : Water::ThrownUp()) {
                const vec3 off = mid - s.at;
                const float reach = 0.35f + 0.75f * std::sqrt(s.size), far = std::sqrt(off[0] * off[0] + off[2] * off[2]);
                if (far < reach && off[1] > -0.3f && off[1] < 1.6f * reach) {
                    const float much = std::min(0.75f, 0.9f * s.size) * (1.0f - far / reach) * (1.0f - 0.5f * std::max(0.0f, off[1]) / (1.6f * reach));
                    splash = std::max(splash, much);
                    if (much > wet + 0.04f) {
                        wets(high + 0.1f, much);
                    }
                }
            }
            dripping += wet;
            // Sand and mud: on the side that came down on it, more on what is wet; none is taken on under water, there it goes
            const float land = snow.HasLand() ? snow.Land(mid[0], mid[2]) : -10000.0f, deep = land - low;
            const bool on_it = body.known > 1.0f && land > -9000.0f && deep > -0.03f && deep < 0.45f && under < 0.15f;
            treads = treads || on_it;
            // (a quick foot throws up some of the mud)
            if (on_it && soil.mud > 0.25f && moves > 2.0f && Pick() < seconds * 1.6f * moves * soil.mud) {
                falling.Throw({{vec3(mid[0], land + 0.04f, mid[2]), p.way * 0.6f, 0.10f + 0.05f * moves * soil.mud}}, Falling::kMud);
            }
            const float damp = std::max(wet, 0.8f * body.soak);
            const float most[2] = {soil.sand * (0.60f + 0.36f * Clamp(damp * 1.6f)), soil.mud * 0.86f};
            for (int k = 0; k < 2; ++k) {
                vec4& g = k == 0 ? body.sandy[p.bone] : body.muddy[p.bone];
                vec3 on(g[0], g[1], g[2]);
                float all = g[3];
                if (on_it && most[k] > 0.02f) {
                    const float stands = std::fabs(p.b[1] - p.a[1]) / std::max(0.01f, length(p.b - p.a) + 0.01f);
                    const float reach = most[k] * (1.0f + (Clamp((deep + 0.03f) / (high - low)) - 1.0f) * stands);
                    const vec3 way = normalize(vec3(0.0f, -1.0f, 0.0f) + p.way * 0.16f);
                    vec3 rest;
                    for (int n = 0; n < 3; ++n) {
                        rest[n] = m.entries[n * 4] * way[0] + m.entries[n * 4 + 1] * way[1] + m.entries[n * 4 + 2] * way[2];
                    }
                    rest = normalize(rest);
                    const float there = std::max(0.0f, all - length(on)) + std::max(0.0f, dot(on, rest));
                    if (there < reach) {
                        const float more = (reach - there) * (1.0f - std::exp(-seconds * (0.35f + 1.8f * moves)));
                        // (what sinks in has it all round)
                        on += rest * (more * (1.0f - 0.6f * Clamp(deep / 0.08f)));
                        all = std::min(all + more, 0.80f + length(on));
                        if (k == 1) {
                            body.fresh = std::min(1.0f, body.fresh + more);
                        }
                    }
                }
                // (dry sand trickles off, what is wet holds it; mud dries and crumbles)
                float goes = on_it ? 0.0f : k == 0 ? (1.0f / 90.0f + 0.045f * std::max(0.0f, moves - 1.0f)) * (1.0f - 0.85f * Clamp(damp * 1.6f)) : 1.0f / 400.0f + 0.006f * std::max(0.0f, moves - 1.0f) * (1.0f - body.fresh);
                goes += under * (k == 0 ? 1.6f : 0.75f) * (1.0f + 0.35f * std::min(6.0f, moves)) + std::min(1.5f, rain) * (k == 0 ? 1.0f / 25.0f : 1.0f / 45.0f);
                const float stays = std::exp(-seconds * goes) * (1.0f - std::min(0.5f, splash * (k == 0 ? 0.35f : 0.2f)));
                g = all * stays < 0.004f ? vec4(0.0f, 0.0f, 0.0f, 0.0f) : vec4(on * stays, all * stays);
                (k == 0 ? sand : mud) += g[3];
            }
        }
        // (what has no body of its own, hands and toes and ears, as what it hangs on)
        const std::vector<int>& parents = mo->rigged_object()->skeleton().parents;
        for (size_t i = 0; i < pose.size() && i < parents.size(); ++i) {
            if (mo->rigged_object()->skeleton().physics_bones[i].bullet_object == NULL && parents[i] >= 0 && (size_t)parents[i] < pose.size()) {
                body.touched[i] = body.touched[parents[i]];
                body.washed[i] = body.washed[parents[i]];
                body.sandy[i] = body.sandy[parents[i]];
                body.muddy[i] = body.muddy[parents[i]];
            }
        }
        body.held = held / parts.size();
        body.dripping = dripping / parts.size();
        body.sand = sand / parts.size();
        body.mud = mud / parts.size();
        {
            // (thrown up the legs as he runs; nothing where he wades)
            const float run = Clamp((speed - 1.5f) / 5.0f), kicks = treads && legs_washed < 0.2f ? run : 0.0f, damp = Clamp(std::max(body.legs_wet, body.dripping * 2.0f));
            const float sand_to = soil.sand * kicks * (0.25f + 0.5f * damp), mud_to = std::min(1.0f, 1.3f * soil.mud) * kicks;
            body.legs_sand = std::max(body.legs_sand, std::min(sand_to, body.legs_sand + seconds * 0.22f * sand_to));
            if (body.legs_mud < mud_to) {
                body.legs_mud = std::min(mud_to, body.legs_mud + seconds * 0.40f * mud_to);
                body.fresh = std::min(1.0f, body.fresh + seconds);
            }
            body.legs_sand *= std::exp(-seconds * (legs_washed * (1.2f + 0.3f * speed) + std::min(1.5f, rain) / 25.0f + (1.0f / 80.0f + 0.02f * speed) * (1.0f - damp)));
            body.legs_mud *= std::exp(-seconds * (legs_washed * (0.6f + 0.2f * speed) + std::min(1.5f, rain) / 60.0f + 1.0f / 400.0f));
            body.fresh = std::max(std::max(Clamp(rain * 2.0f), Clamp(body.dripping * 2.0f)), body.fresh - seconds / 100.0f);
        }
        const float legs_in = in > 0 ? Clamp(Now().deep * 1.3f) : 0.0f;
        // Snow
        float melts = 0.0f;
        const auto less = [&](float& of, float by) {
            by = std::min(of, by);
            of -= by;
            return by;
        };
        if (falls > 0.02f) {
            body.snow = std::min(1.0f, body.snow + seconds * std::min(1.5f, falls) / 55.0f * (1.0f - 0.5f * Clamp(shaken / 4.0f)));
        }
        body.legs_snow = std::max(body.legs_snow, std::min(legs_in, body.legs_snow + seconds * legs_in * 0.45f * std::min(3.0f, speed)));
        less(body.snow, seconds * body.snow * shaken * 0.045f);
        less(body.legs_snow, in > 0 ? 0.0f : seconds * body.legs_snow * shaken * 0.03f);
        melts += less(body.snow, seconds * warm * (1.0f + 6.0f * Clamp(rain)));
        melts += 0.5f * gone / parts.size();
        const float legs = less(body.legs_snow, in > 0 ? 0.0f : seconds * (1.0f / 60.0f + warm));
        // Water
        body.soak = Clamp(body.soak + seconds * std::min(1.5f, rain) / 38.0f + 0.45f * melts);
        if (rain < 0.05f) {
            body.soak = std::max(0.0f, body.soak - seconds * (1.0f + 0.15f * speed) / 210.0f);
        }
        const float splashed = on_ground && air.deep < 0.2f ? air.wet * (0.35f + 0.65f * air.puddles) * body.open : 0.0f;
        if (body.legs_wet < splashed) {
            body.legs_wet = std::min(splashed, body.legs_wet + seconds * splashed * 0.16f * std::min(5.0f, speed));
        } else {
            body.legs_wet = std::max(0.0f, body.legs_wet - seconds / 150.0f);
        }
        body.legs_wet = Clamp(body.legs_wet + 0.6f * legs);
        if (config.HasKey("weather_body_wet")) {  // (diagnostics)
            body.soak = Clamp(config["weather_body_wet"].toNumber<float>());
        }
        if (config.HasKey("weather_body_snow")) {
            body.snow = Clamp(config["weather_body_snow"].toNumber<float>());
        }
        for (int k = 0; k < 2; ++k) {
            const char* name = k == 0 ? "weather_body_sand" : "weather_body_mud";
            if (config.HasKey(name) && config[name].toNumber<float>() >= 0.0f) {
                const float all = Clamp(config[name].toNumber<float>());
                for (vec4& g : k == 0 ? body.sandy : body.muddy) {
                    g = vec4(0.0f, 0.0f, 0.0f, all);
                }
                (k == 0 ? body.sand : body.mud) = (k == 0 ? body.legs_sand : body.legs_mud) = all;
            }
        }
        // What one sees of it round the body, near by: drops that burst on it, drops that fall off it, snow that is thrown off
        const float away = distance_squared(mo->position, eye);
        if (away > 14.0f * 14.0f || !mo->visible) {
            continue;
        }
        const auto somewhere = [&](float up) {
            const Part& p = parts[(size_t)(Pick() * parts.size()) % parts.size()];
            const float round = Pick() * 6.2832f;
            return p.a + (p.b - p.a) * Pick() + vec3(std::cos(round) * p.thick * 0.6f, p.thick * up, std::sin(round) * p.thick * 0.6f);
        };
        body.drips_next -= seconds * (26.0f * std::min(1.5f, rain));
        while (body.drips_next < 0.0f) {
            body.drips_next += 0.5f + Pick();
            const vec3 at = somewhere(1.1f);
            if (at[1] > mo->position[1]) {  // (its upper half: the rest is under that)
                falling.Burst(at, 0.010f + 0.016f * Pick());
            }
        }
        body.falls_next -= seconds * ((body.soak > 0.35f ? (body.soak - 0.35f) * (rain > 0.05f ? 22.0f : 12.0f * body.soak) : 0.0f) + 16.0f * std::max(0.0f, body.dripping - 0.12f) * body.dripping);
        while (body.falls_next < 0.0f) {
            body.falls_next += 0.5f + Pick();
            falling.Drip(somewhere(-1.0f), mo->position[1] - 1.2f);
        }
        if (body.sand > 0.05f && shaken > 0.5f) {
            const Part& p = parts[(size_t)(Pick() * parts.size()) % parts.size()];
            const float on = p.bone < body.sandy.size() ? std::min(1.0f, body.sandy[p.bone][3]) : 0.0f;
            if (Pick() < seconds * shaken * 3.0f * on * (1.0f - Clamp(body.dripping * 3.0f))) {
                falling.Throw({{p.b, p.way * 0.4f, 0.04f + 0.10f * on, body.sand_color}}, Falling::kSand);
            }
        }
        if (body.snow + body.held > 0.06f && shaken > 0.5f) {
            const Part& p = parts[(size_t)(Pick() * parts.size()) % parts.size()];
            const float on = std::min(1.0f, body.snow + (p.bone < body.touched.size() ? body.touched[p.bone][3] : 0.0f));
            if (Pick() < seconds * shaken * 3.0f * on) {
                falling.Throw({{p.b + vec3(0.0f, p.thick, 0.0f), p.way * 0.5f, 0.05f + 0.12f * on}});
            }
        }
    }
    if (g_frame % 600 == 0) {
        for (auto i = g_bodies.begin(); i != g_bodies.end();) {
            i = g_frame - i->second.seen < 20000 ? std::next(i) : g_bodies.erase(i);  // (gone for minutes)
        }
    }
}

void ClearBodies() { g_bodies.clear(); }

void SetBody(Shaders* shaders, int character, const Model& model) {
    const auto found = g_bodies.find(character);
    const OnBody body = found == g_bodies.end() ? OnBody() : found->second;
    const float tall = std::max(0.01f, model.max_coords[1] - model.min_coords[1]);
    shaders->SetUniformVec4("body_weather", vec4(body.soak, body.snow, body.held, std::min(1.0f, body.rained)));
    shaders->SetUniformVec4("body_legs", vec4(model.min_coords[1], 1.0f / tall, body.legs_wet, body.legs_snow));
    shaders->SetUniformVec4("body_sand", vec4(body.sand_color, body.sand + body.legs_sand));
    shaders->SetUniformVec4("body_mud", vec4(body.legs_sand, body.legs_mud, body.fresh, body.mud + body.legs_mud));
}

float Soaked(int character, size_t bone) {
    const auto found = g_bodies.find(character);
    if (found == g_bodies.end()) {
        return 0.0f;
    }
    const OnBody& body = found->second;
    float wet = body.soak;
    if (bone < body.washed.size()) {
        const vec4& w = body.washed[bone];
        wet = std::max(wet, std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]));
    }
    if (bone < body.muddy.size()) {
        wet = std::max(wet, 0.8f * body.muddy[bone][3] * (0.4f + 0.6f * body.fresh));
    }
    return Clamp(wet);
}

void CopyTouched(int character, vec4* to, size_t bones) {
    const auto found = g_bodies.find(character);
    const std::vector<vec4>* of[kBoneTexels] = {};
    if (found != g_bodies.end()) {
        const OnBody& body = found->second;
        of[0] = &body.touched;
        of[1] = &body.washed;
        of[2] = &body.sandy;
        of[3] = &body.muddy;
    }
    for (size_t i = 0; i < bones; ++i) {
        for (int k = 0; k < kBoneTexels; ++k) {
            to[i * kBoneTexels + k] = of[k] != NULL && i < of[k]->size() ? (*of[k])[i] : vec4(0.0f, 0.0f, 0.0f, 0.0f);
        }
    }
}

}  // namespace Weather
