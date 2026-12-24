// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
#include "season.h"
#include "air.h"

#include <Internal/config.h>
#include <Math/vec3math.h>

#include <algorithm>
#include <cmath>

extern Config config;

namespace {

Weather::Season g_season;
float g_told = 1.4f;

float Smooth(float from, float to, float x) {
    x = std::max(0.0f, std::min(1.0f, (x - from) / (to - from)));
    return x * x * (3.0f - 2.0f * x);
}

float Round(float year) { return year - 4.0f * std::floor(year / 4.0f); }

void Follow(float y) {
    Weather::Season& s = g_season;
    s.year = y;
    const bool spring = y < 1.0f;
    s.fresh = Smooth(0.10f, 0.35f, y) * (1.0f - Smooth(0.80f, 1.15f, y));
    s.dry = (0.42f * Smooth(0.95f, 1.30f, y) + 0.58f * Smooth(1.45f, 1.95f, y)) * (1.0f - 0.5f * Smooth(2.10f, 2.50f, y)) * (1.0f - Smooth(2.90f, 3.10f, y));
    s.turned = spring ? 1.0f - Smooth(0.0f, 0.16f, y) : Smooth(2.0f, 2.62f, y);
    s.bare = spring ? 1.0f - Smooth(0.18f, 0.55f, y) : Smooth(2.30f, 3.0f, y);
    s.dead = spring ? 1.0f - Smooth(0.08f, 0.45f, y) : Smooth(2.55f, 3.05f, y);
    s.flowers = Smooth(0.25f, 0.50f, y) * (1.0f - 0.68f * Smooth(0.95f, 1.30f, y)) * (1.0f - Smooth(1.90f, 2.50f, y));
    s.seeds = Smooth(0.70f, 1.25f, y) * (1.0f - 0.7f * Smooth(2.40f, 3.0f, y));
    s.fallen = spring ? 0.6f + 0.4f * (1.0f - Smooth(0.0f, 0.6f, y)) : 0.6f + 1.4f * Smooth(2.15f, 2.85f, y) - 1.0f * Smooth(3.10f, 3.90f, y);
    s.pollen = Smooth(0.30f, 0.55f, y) * (1.0f - 0.65f * Smooth(1.0f, 1.5f, y)) * (1.0f - Smooth(1.9f, 2.3f, y));
    s.insects = Smooth(0.30f, 0.55f, y) * (1.0f - 0.60f * Smooth(1.0f, 1.35f, y)) * (1.0f - Smooth(1.9f, 2.4f, y));
    s.fireflies = Smooth(1.0f, 1.2f, y) * (1.0f - Smooth(1.7f, 2.0f, y));
}

}  // namespace

namespace Weather {

const Season& Year() { return g_season; }

void ClearYear() {
    g_told = 1.4f;
    Follow(g_told);
}

void TellYear(float year) {
    if (year >= 0.0f && year <= 1000.0f) {
        g_told = Round(year);
    }
}

void TurnYear(float seconds, bool at_once) {
    float to = g_told;
    if (config.HasKey("weather_year")) {  // (diagnostics)
        to = Round(std::max(0.0f, std::min(100.0f, config["weather_year"].toNumber<float>())));
        at_once = true;
    }
    const float ahead = Round(to - g_season.year);
    // (a hair behind: the clock of another PC, not the year before)
    if (at_once || ahead > 3.95f || ahead < 0.0005f) {
        Follow(to);
        return;
    }
    Follow(Round(g_season.year + std::min(ahead, seconds * std::min(0.035f, 0.002f + 0.12f * ahead))));
}

Grows GrowsAs(const std::string& file) {
    if (file.find("flower") != std::string::npos || file.find("Flower") != std::string::npos) {
        return kFlowers;
    }
    if (file.find("GrassSeed") != std::string::npos) {
        return kSeedHeads;
    }
    if (file.find("cattail") != std::string::npos) {
        return kReeds;
    }
    return file.find("fern") != std::string::npos ? kFerns : kAlways;
}

bool Leafy(const std::string& file) {
    for (const char* name : {"fern", "HoneySuckle", "ForkedWeed", "Groundcover1", "Groundcover2", "creeper"}) {
        if (file.find(name) != std::string::npos) {
            return true;
        }
    }
    return false;
}

float Stands(Grows what) {
    const Season& s = g_season;
    return what == kFlowers ? s.flowers : what == kSeedHeads ? s.seeds : what == kFerns ? 1.0f - 0.85f * s.dead : 1.0f;
}

float Late(float x, float z) { return 1.0f - Smooth(0.15f, 0.85f, Noise(x * 0.13f, z * 0.13f)); }

vec3 Autumn(float x, float z) {
    const float hue = Smooth(0.15f, 0.85f, Noise(x * 0.06f + 37.0f, z * 0.06f + 37.0f));
    const vec3 gold(1.55f, 1.12f, 0.22f), copper(1.75f, 0.80f, 0.20f), red(1.80f, 0.50f, 0.24f);
    return hue < 0.6f ? gold + (copper - gold) * Smooth(0.35f, 0.6f, hue) : copper + (red - copper) * Smooth(0.72f, 0.9f, hue);
}

vec4 SeasonNow() { return vec4(g_season.fresh, g_season.dry, g_season.turned * (1.0f - g_season.dead), 0.0f); }

}  // namespace Weather
