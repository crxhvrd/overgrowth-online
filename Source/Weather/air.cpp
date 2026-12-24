// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
#include "air.h"
#include "gusts.h"
#include "season.h"
#include "storm.h"

#include <Graphics/shaders.h>
#include <Graphics/temporal.h>
#include <Internal/config.h>
#include <Internal/timer.h>
#include <Math/vec2math.h>
#include <Math/vec4.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

extern Config config;
extern Timer game_timer;

namespace {

Weather::Air g_air;
float g_age = 0.0f;
double g_minutes = -1.0;  // the forecast's, when the land was last wetted by it

// The land in `seconds` of that much rain, or of none: wet within half a minute, its puddles in a few; dry again much later
void Soak(float rain, float seconds) {
    Weather::Air& a = g_air;
    const float blows = length(a.steady);
    if (rain > 0.02f) {
        const float most = std::min(1.0f, 0.25f + rain * 2.0f), full = std::min(1.0f, 0.15f + rain);
        a.wet = std::max(a.wet, std::min(most, a.wet + seconds * (0.4f + rain) / 40.0f));
        a.puddles = std::max(a.puddles, std::min(full, a.puddles + seconds * rain / 90.0f));
    } else {
        a.wet = std::max(a.puddles > 0.02f ? 0.25f : 0.0f, a.wet - seconds * (0.7f + 0.8f * blows) / 240.0f);
        a.puddles = std::max(0.0f, a.puddles - seconds * (0.7f + 0.8f * blows) / 420.0f);
    }
}

// Snow in `seconds` of that much of it: all of it lies after some three minutes of thick snow, and is gone again some five minutes after it
// ended, sooner in rain. In winter it stays
void Settle(float snow, float rain, float seconds) {
    Weather::Air& a = g_air;
    const float was = a.deep, least = a.winter && Weather::Year().year > 2.95f ? 0.75f : 0.0f;
    if (snow > 0.02f) {
        a.deep = std::min(1.0f, a.deep + seconds * std::min(1.5f, snow) / 190.0f);
        a.wet = std::max(0.0f, a.wet - seconds / 60.0f);
        a.puddles = std::max(0.0f, a.puddles - seconds / 60.0f);
    } else if (a.deep < least) {  // (winter comes: it is there within a minute)
        a.deep = std::min(least, a.deep + seconds / 70.0f);
    } else if (a.deep > least) {
        a.deep = std::max(least, a.deep - seconds * (1.0f + 3.0f * std::min(1.0f, rain)) / 300.0f);
        // (the ground under it is wet when it is gone)
        a.wet = std::max(a.wet, std::min(0.6f, a.wet + (was - a.deep) * 1.5f));
    }
}

}  // namespace

namespace Weather {

const Air& Now() { return g_air; }

void Clear() {
    g_air = Air();
    g_age = 0.0f;
    g_minutes = -1.0;
    ClearStorm();
    ClearYear();
    ClearWhirls();
}

void Fall(const std::string& words) {
    float rain = 0.0f, fog = 0.0f, snow = 0.0f, year = -1.0f;
    int storm = 0, winter = 0;
    if (sscanf(words.c_str(), "%f %d %f %f %d %f", &rain, &storm, &fog, &snow, &winter, &year) < 1 || !(rain >= 0.0f) || !(snow >= 0.0f)) {
        return;
    }
    SayFog(fog);
    TellYear(year);
    g_air.rain = std::min(rain, 2.0f);
    g_air.storm = storm != 0;
    g_air.snow = std::min(snow, 2.0f);
    if ((winter != 0) != g_air.winter) {
        g_air.winter = winter != 0;
        if (g_age < 6.0f) {
            g_minutes = -1.0;  // (as it was when all of this began)
        }
    }
}

void Update(float seconds, const vec2& wind, double minutes, const std::function<float(double)>& rained) {
    Air& a = g_air;
    const float kGround = 0.3f;  // (of the wind at the clouds; Fronts::Forecast::At)
    const vec2 blows = wind * (kGround * 0.1f);
    TurnYear(seconds, g_age <= 6.0f);
    const float k = g_age <= 0.0f ? 1.0f : 1.0f - std::exp(-seconds / 4.0f);
    a.steady += (blows - a.steady) * k;
    // (it lulls, freshens and veers all the time)
    static vec2 breath(1.0f, 0.0f);
    vec2 to = Breath(minutes >= 0.0 ? minutes * 60.0 : (double)g_age);
    if (config.HasKey("weather_blows")) {  // (diagnostics: held)
        to = vec2(config["weather_blows"].toNumber<float>(), 0.0f);
    }
    breath += (to - breath) * (g_age <= 0.0f ? 1.0f : 1.0f - std::exp(-seconds / 0.5f));
    const float turn_x = std::cos(breath[1]), turn_z = std::sin(breath[1]);
    a.wind = vec2(a.steady[0] * turn_x - a.steady[1] * turn_z, a.steady[0] * turn_z + a.steady[1] * turn_x) * breath[0];
    a.gone += a.wind * (10.0f * 1.5f * seconds);
    if (minutes >= 0.0) {
        if (g_minutes < 0.0 || std::fabs(minutes - g_minutes) > 0.5) {
            // (come later, or the forecast was moved: what fell in the quarter of an hour before)
            a.wet = a.puddles = 0.0f;
            a.deep = a.winter ? 0.85f : 0.0f;
            for (double m = std::max(0.0, minutes - 15.0); m < minutes; m += 0.1) {
                Soak(a.winter ? 0.0f : rained(m), 6.0f);
                Settle(a.winter ? rained(m) : 0.0f, 0.0f, 6.0f);
            }
        } else {
            Soak(a.rain, seconds);
            Settle(a.snow, a.rain, seconds);
        }
        g_minutes = minutes;
    } else {
        g_minutes = -1.0;
        if (g_age < 6.0f && a.rain > 0.3f) {  // (a level that begins in the rain: it has rained for a while)
            a.wet = 1.0f;
            a.puddles = std::max(a.puddles, 0.8f);
        }
        if (g_age < 6.0f && (a.snow > 0.1f || a.winter)) {
            a.deep = 1.0f;
        }
        Soak(a.rain, seconds);
        Settle(a.snow, a.rain, seconds);
    }
    g_age += seconds;
    if (config.HasKey("weather_snow")) {  // (diagnostics)
        a.deep = std::max(0.0f, std::min(1.0f, config["weather_snow"].toNumber<float>()));
    }
    // (the season's doing, not the snow's: in July it lies on green grass)
    a.look = Year().dead;
    if (config.HasKey("weather_look")) {  // (diagnostics)
        a.look = std::max(0.0f, std::min(1.0f, config["weather_look"].toNumber<float>()));
    }
    if (config.HasKey("weather_wet")) {  // (diagnostics)
        a.wet = a.puddles = std::max(0.0f, std::min(1.0f, config["weather_wet"].toNumber<float>()));
    }
}

float Noise(float x, float z) {
    const float cx = std::floor(x), cz = std::floor(z);
    float fx = x - cx, fz = z - cz;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fz = fz * fz * (3.0f - 2.0f * fz);
    const auto hash = [](int32_t a, int32_t b) {
        uint32_t h = ((uint32_t)a * 0x9E3779B1u) ^ ((uint32_t)b * 0x85EBCA77u);
        h ^= h >> 15;
        h *= 0x2C1B3C6Du;
        h ^= h >> 12;
        return (float)(h >> 8) / 16777215.0f;
    };
    const int32_t i = (int32_t)cx, k = (int32_t)cz;
    const float a = hash(i, k), b = hash(i + 1, k), c = hash(i, k + 1), d = hash(i + 1, k + 1);
    const float near_side = a + (b - a) * fx, far_side = c + (d - c) * fx;
    return near_side + (far_side - near_side) * fz;
}

float Gust(float x, float z) {
    x -= g_air.gone[0];
    z -= g_air.gone[1];
    const float n = 0.56f * Noise(x / 80.0f, z / 80.0f) + 0.44f * Noise(x / 30.0f + 31.7f, z / 30.0f + 31.7f);
    const float t = std::max(0.0f, std::min(1.0f, (n - 0.24f) / (0.78f - 0.24f)));
    return t * t * (3.0f - 2.0f * t);
}

float Push(float gust) { return length(g_air.wind) * (0.35f + 1.30f * gust * gust); }

vec4 Bends() {
    const float much = 1.0f - 0.40f * g_air.deep;
    return vec4(g_air.wind[0] * much, g_air.wind[1] * much, g_air.gone[0], g_air.gone[1]);
}

void SetWind(Shaders* shaders) {
    shaders->SetUniformVec4("wind_now", Bends());
}

void SetWindBefore(Shaders* shaders) {
    static vec4 wind[2];  // (last frame's, this one's)
    static float time[2] = {0.0f, 0.0f};
    static uint64_t of = UINT64_MAX;
    const uint64_t frame = Temporal::Frame();
    if (of != frame) {
        const vec4 now = Bends();
        const bool last = of != UINT64_MAX && of + 1 == frame;
        wind[0] = last ? wind[1] : now;
        time[0] = last ? time[1] : game_timer.GetRenderTime();
        wind[1] = now;
        time[1] = game_timer.GetRenderTime();
        of = frame;
    }
    shaders->SetUniformVec4("wind_was", wind[0]);
    shaders->SetUniformFloat("time_was", time[0]);
}

float Haze() { return 1.0f + 1.6f * std::min(1.2f, g_air.rain) + 2.4f * std::min(1.6f, g_air.snow); }

}  // namespace Weather
