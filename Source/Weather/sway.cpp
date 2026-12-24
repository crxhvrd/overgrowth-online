// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
#include "sway.h"

#include <Graphics/model.h>
#include <MapGen/land.h>
#include <Math/vec2math.h>
#include <Math/vec3math.h>
#include <Weather/air.h>
#include <Weather/meadow.h>

#include <algorithm>
#include <cmath>

namespace {

float Smooth(float from, float to, float x) {
    const float t = std::max(0.0f, std::min(1.0f, (x - from) / (to - from)));
    return t * t * (3.0f - 2.0f * t);
}

const land::Part* FindPart(const std::string& path, float* height) {
    if (path.find("Objects/Forest/") == std::string::npos) {
        return NULL;
    }
    for (int i = 0; i < land::TreeSpecies; ++i) {
        for (const land::Part& part : land::trees[i].parts) {
            const std::string file = part.file;  // (and "<tree>_leaves_whole.xml", its leaves at no distance's thinning)
            if (path == file || (path.find("_leaves_whole.") != std::string::npos && file.find("_leaves.") != std::string::npos &&
                                 path.compare(0, path.find("_leaves_whole."), file, 0, file.find("_leaves.")) == 0)) {
                *height = land::trees[i].height;
                return &part;
            }
        }
    }
    return NULL;
}

}  // namespace

namespace Weather {

bool TreeWood(const std::string& path) {
    float height;
    return (path.find("_trunk.") != std::string::npos || path.find("_more") != std::string::npos) && FindPart(path, &height) != NULL;
}

vec4 Foot(const std::string& path, const Model& model) {
    float height = 0.0f;
    if (const land::Part* part = FindPart(path, &height)) {
        return vec4((float)-part->centre.x, (float)-part->centre.y, (float)-part->centre.z, height);
    }
    float low = 0.0f, high = 0.0f;
    for (size_t i = 1; i < model.vertices.size(); i += 3) {
        low = i == 1 ? model.vertices[i] : std::min(low, model.vertices[i]);
        high = i == 1 ? model.vertices[i] : std::max(high, model.vertices[i]);
    }
    return vec4(0.0f, low, 0.0f, std::max(0.05f, high - low));
}

bool Blows() { return length(Now().wind) >= 0.001f; }

vec2 Lean(const vec3& foot, float height, float time, const vec3& eye) {
    const vec2 wind = Now().wind;
    const float speed = length(wind), away = distance(foot, eye);
    if (speed < 0.001f || away > kSwaysWithin) {
        return vec2(0.0f, 0.0f);
    }
    const vec2 way = wind / speed;
    const float push = Push(Gust(foot[0], foot[2]));
    const float pace = 44.0f / (height + 4.0f), own = Noise(foot[0] * 0.37f, foot[2] * 0.37f) * 18.85f;
    const float along = 1.0f + 0.50f * std::sin(pace * time + own) + 0.30f * std::sin(pace * 1.73f * time + own * 1.9f);
    const float across = 0.42f * std::sin(pace * 0.87f * time + own * 1.3f);
    const float give = (0.150f + (0.026f - 0.150f) * Smooth(1.0f, 10.0f, height)) * std::pow(10.0f / std::max(height, 10.0f), 0.75f);
    const float much = give * push / (1.0f + 0.35f * push) * (1.0f - Smooth(110.0f, kSwaysWithin, away));
    return vec2(way[0] * along - way[1] * across, way[1] * along + way[0] * across) * much;
}

vec3 BladeLean(const vec3& foot, float time) {
    const vec4 wind = Bends();
    const float speed = std::sqrt(wind[0] * wind[0] + wind[1] * wind[1]), tip = 0.8f;  // (that part of it is where the slant is right)
    vec2 bend(0.0f);
    if (speed >= 0.001f) {
        const vec2 way(wind[0] / speed, wind[1] / speed);
        const float x = foot[0] - wind[2], z = foot[2] - wind[3], gust = Gust(foot[0], foot[2]);
        const float wave = Smooth(0.25f, 0.80f, 0.65f * Noise(x * 0.21f + 5.1f, z * 0.21f + 5.1f) + 0.35f * Noise(x * 0.55f + 11.9f, z * 0.55f + 11.9f));
        const float push = speed * (0.30f + 0.55f * gust * gust + (0.35f + 1.15f * gust) * wave);
        const float own = Noise(std::floor(foot[0] * 9.0f), std::floor(foot[2] * 9.0f)), late = tip * 0.9f;  // (at whole places it is the hash itself)
        const float spring = 0.65f * std::sin(time * (7.0f + 2.5f * own) + own * 6.28f + foot[0] * 0.9f + foot[2] * 0.7f - late) +
                             0.35f * std::sin(time * (12.0f + 3.0f * own) + own * 17.0f - late * 1.6f);
        const float lean = 1.12f * (1.0f - std::exp(-1.15f * push * (0.80f + 0.30f * spring * (0.4f + 0.6f * wave)) * (0.75f + 0.5f * own)));
        const float aside = 0.22f * push / (1.0f + push) * std::sin(time * (5.2f + 2.0f * own) + own * 9.0f - late);
        bend = vec2(way[0] * lean - way[1] * aside, way[1] * lean + way[0] * aside) * (1.0f - 0.55f * Smooth(0.0f, 0.35f, Now().deep));
    }
    // (BladeBoth and BladeBend)
    const vec2 pushed = Pushed(foot[0], foot[2]);
    bend = pushed + bend * (1.0f - 0.85f * Smooth(0.25f, 1.2f, length(pushed)));
    const float most = length(bend), far_over = std::min(1.5f, most);
    if (far_over < 0.0005f) {
        return vec3(0.0f);
    }
    const float low = far_over * (0.35f + 0.58f * Smooth(0.85f, 1.5f, far_over)), turn = 0.5f * (far_over - low) * tip, middle = low + turn;
    const float chord = turn < 0.01f ? 1.0f : std::sin(turn) / turn, aside = std::sin(middle) * chord / most;
    return vec3(bend[0] * aside, std::cos(middle) * chord - 1.0f, bend[1] * aside);
}

void LeanBlade(float* t, const vec3& lean) {
    for (int column = 0; column < 3; ++column) {
        const float up = t[column * 4 + 1];
        t[column * 4] += lean[0] * up;
        t[column * 4 + 1] += lean[1] * up;
        t[column * 4 + 2] += lean[2] * up;
    }
}

void LeanTransform(float* t, const vec2& lean, float foot_height) {
    for (int column = 0; column < 4; ++column) {
        const float up = t[column * 4 + 1] - (column == 3 ? foot_height : 0.0f);
        t[column * 4] += lean[0] * up;
        t[column * 4 + 2] += lean[1] * up;
    }
}

}  // namespace Weather
