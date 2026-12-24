// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: what makes the wind alive. It never blows evenly: it lulls, freshens, comes in squalls and veers about (Breath), the
// same for everyone who plays together. The gusts that drift over the land (air.h, Gust) grow and quicken with it, and with them all that
// they move: trees, grass, leaves, rain. And now and then a small whirl of air runs over the ground, for as long as it can hold together.
#pragma once

#include <Math/vec2.h>
#include <Math/vec3.h>

#include <functional>
#include <vector>

namespace Weather {

// The weather's own wind as it blows at a time (seconds): its strength times .x, turned by .y (radians)
vec2 Breath(double at);

struct Whirl {
    vec3 at;              // its foot
    vec2 way = vec2(0.0f);
    float round = 1.4f;   // metres from its middle to where it is fastest
    float fast = 3.5f;    // metres a second there
    float turns = 1.0f;   // 1 or -1
    float age = 0.0f, lasts = 8.0f, own = 0.0f;
    float Now() const;    // 0 .. 1: it comes and goes
};
const std::vector<Whirl>& Whirls();
void BeginWhirl(const vec3& foot, float round, float fast, float lasts, float own);
// `ground`: how high it is at a place; `was` where it isn't known. One that comes against a rock ends
void MoveWhirls(float seconds, const std::function<float(float x, float z, float was)>& ground);
void ClearWhirls();
// The air at a place in the whirls: metres a second. `hold`: how much it is theirs, 0 .. 1
vec3 InWhirls(const vec3& at, float* hold);

// How much the air rises at a place where the gust is `here`, metres a second: at the front of one that comes on it is thrown up
float Rises(float x, float z, float here);

}  // namespace Weather
