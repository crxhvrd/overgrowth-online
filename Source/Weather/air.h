// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the weather down where one walks: the wind and its gusts, how wet the land is, how full its puddles. Shaders have it
// from ClusterInfo (weather_ground.glsl) and what grows from the uniform `wind_now` (weather_wind.glsl).
#pragma once

#include <Math/vec2.h>
#include <Math/vec4.h>

#include <functional>
#include <string>

class Shaders;

namespace Weather {

struct Air {
    float rain = 0.0f;     // now, 0 .. 1 (more: a downpour)
    bool storm = false;
    float wet = 0.0f;      // the land, 0 dry .. 1
    float puddles = 0.0f;  // 0 none .. 1 all of them full
    float snow = 0.0f;     // falls now, as `rain`
    float deep = 0.0f;     // what lies of it, 0 none .. 1 as deep as it gets
    bool winter = false;   // it stays, and what the forecast brings is snow
    float look = 0.0f;     // of grass and turf: 0 alive .. 1 dead for the winter (season.h)
    vec2 wind = vec2(0.0f, 0.0f);  // on the ground just now: its way, 1 for ten metres a second
    vec2 steady = vec2(0.0f, 0.0f);  // ... without its lulls and squalls (gusts.h)
    vec2 gone = vec2(0.0f, 0.0f);  // how far its gusts have come, metres
};
const Air& Now();

// A level begins (or its live sky ends): dry and still
void Clear();
// What falls, as gameplay/weather.as has it: "<rain> <storm> <fog> <snow> <winter> <time of year>"
void Fall(const std::string& words);
// Once a frame, under a live sky. `wind`: at the clouds, metres a second. `rained`: how hard it rained at a minute of the forecast, and
// `minutes` where that is now (below 0: the weather is a chosen one), so that the land is as wet for a player who comes later
void Update(float seconds, const vec2& wind, double minutes, const std::function<float(double)>& rained);

// Smooth noise over the plane, 0 .. 1, and how strong the wind is at a place just now, 0 .. 1 (weather_wind.glsl, WindNoise and WindGust)
float Noise(float x, float z);
float Gust(float x, float z);
float Push(float gust);
// The wind for what grows, as weather_wind.glsl has it: less of it bends what is under snow
vec4 Bends();
// `wind_now` for the bound program (no wind: what grows stirs as it always did)
void SetWind(Shaders* shaders);
// ... and last frame's, `wind_was` and `time_was`, for what writes its motion
void SetWindBefore(Shaders* shaders);
// How much thicker the rain makes the air
float Haze();

}  // namespace Weather
