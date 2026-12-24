// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
#include "gusts.h"

#include <Math/vec2math.h>
#include <Math/vec3math.h>
#include <Weather/air.h>

#include <algorithm>
#include <cmath>

namespace {

std::vector<Weather::Whirl> g_whirls;

float Smooth(float from, float to, float x) {
    const float t = std::max(0.0f, std::min(1.0f, (x - from) / (to - from)));
    return t * t * (3.0f - 2.0f * t);
}

}  // namespace

namespace Weather {

vec2 Breath(double at) {
    // (the noise wants small numbers: round again after some nine hours)
    const float t = (float)std::fmod(std::max(0.0, at), 32768.0);
    const float slow = Smooth(0.22f, 0.78f, Noise(t / 48.0f, 3.5f)), quick = Smooth(0.20f, 0.80f, Noise(t / 18.0f, 17.5f));
    // (a squall: every two minutes or so, some twenty to thirty seconds long)
    const float squall = Smooth(0.60f, 0.80f, Noise(t / 30.0f, 41.5f));
    const float strong = 0.40f + 0.80f * slow + 0.45f * quick * (0.4f + 0.6f * slow) + 0.95f * squall;
    const float veers = (Noise(t / 55.0f, 63.5f) - 0.5f) * 1.5f + (Noise(t / 20.0f, 87.5f) - 0.5f) * 0.55f;
    return vec2(strong, veers);
}

float Whirl::Now() const { return Smooth(0.0f, 1.6f, age) * Smooth(0.0f, 2.2f, lasts - age); }

const std::vector<Whirl>& Whirls() { return g_whirls; }

void BeginWhirl(const vec3& foot, float round, float fast, float lasts, float own) {
    Whirl w;
    w.at = foot;
    w.way = ::Weather::Now().wind * 4.0f;
    w.round = round;
    w.fast = fast;
    w.lasts = lasts;
    w.own = own;
    w.turns = own < 0.5f ? 1.0f : -1.0f;
    g_whirls.push_back(w);
}

void MoveWhirls(float seconds, const std::function<float(float x, float z, float was)>& ground) {
    for (size_t i = 0; i < g_whirls.size();) {
        Whirl& w = g_whirls[i];
        w.age += seconds;
        if (w.age >= w.lasts) {
            w = g_whirls.back();
            g_whirls.pop_back();
            continue;
        }
        // (it goes with the wind, but wanders)
        const float turn = 6.28f * w.own + 1.3f * w.age + 1.2f * std::sin(0.9f * w.age + 9.0f * w.own);
        const vec2 to = ::Weather::Now().wind * 5.0f + vec2(std::cos(turn), std::sin(turn)) * 0.9f;
        w.way += (to - w.way) * std::min(1.0f, seconds * 1.5f);
        w.at[0] += w.way[0] * seconds;
        w.at[2] += w.way[1] * seconds;
        const float high = ground(w.at[0], w.at[2], w.at[1]);
        if (std::fabs(high - w.at[1]) > 0.7f) {
            w.lasts = std::min(w.lasts, w.age + 0.7f);
        } else {
            w.at[1] = high;
        }
        ++i;
    }
}

void ClearWhirls() { g_whirls.clear(); }

vec3 InWhirls(const vec3& at, float* hold) {
    vec3 sum(0.0f);
    *hold = 0.0f;
    for (const Whirl& w : g_whirls) {
        const float up = at[1] - w.at[1], tall = 2.6f * w.round;
        // (it widens as it goes up, and leans with its way)
        const float round = w.round * (0.8f + 0.35f * std::max(0.0f, up) / tall);
        const float x = at[0] - w.at[0] - w.way[0] * 0.12f * up, z = at[2] - w.at[2] - w.way[1] * 0.12f * up, off = std::sqrt(x * x + z * z);
        if (off > 3.2f * round || up > 1.5f * tall || up < -1.0f) {
            continue;
        }
        const float in = off / round, high = 1.0f - Smooth(0.75f * tall, 1.5f * tall, up), much = w.Now() * high;
        const float round_it = w.fast * much * in * std::exp(1.0f - in), l = 1.0f / std::max(0.05f, off);
        const float inward = 0.34f * round_it * (1.0f - 1.7f * Smooth(0.45f * tall, tall, up));  // (in at its foot, out at its top)
        const vec2 out(x * l, z * l);
        sum += vec3(-out[1] * w.turns * round_it - out[0] * inward + w.way[0] * much, 0.62f * w.fast * much * std::exp(-0.55f * in * in), out[0] * w.turns * round_it - out[1] * inward + w.way[1] * much);
        *hold = std::max(*hold, much * (1.0f - Smooth(1.6f, 3.2f, in)));
    }
    return sum;
}

float Rises(float x, float z, float here) {
    const vec2 wind = ::Weather::Now().wind;
    const float speed = length(wind);
    if (speed < 0.001f) {
        return 0.0f;
    }
    const float ahead = Gust(x + wind[0] / speed * 8.0f, z + wind[1] / speed * 8.0f);
    return speed * 9.0f * std::max(0.0f, here - ahead);
}

}  // namespace Weather
