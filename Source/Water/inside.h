// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: what the files of Source/Water share
#pragma once

#include "water.h"

#include <Graphics/textureref.h>

#include <algorithm>
#include <cmath>
#include <vector>

class SnowGround;
class EnvObject;

namespace Water {

const float kNone = -10000.0f;

inline int Down(float x) { return (int)std::floor(x); }
// (`from` may be the larger one)
inline float Smooth(float from, float to, float x) {
    x = std::max(0.0f, std::min(1.0f, (x - from) / (to - from)));
    return x * x * (3.0f - 2.0f * x);
}

// lake.cpp: the map, one place a metre (kSide of them across), of the open water without the brooks
const int kSide = 1024;
struct Lake {
    bool any = false;    // water of some kind
    bool open = false;   // ... a lake, a river or the sea
    bool sea = false;    // on to the horizon
    enum Kind { kLake, kPond, kRiver, kFen, kSea } kind = kLake;
    float from = 0.0f;   // where the map begins, x and z
    float place = 1.0f;  // metres each
    float sea_level = 0.0f;
    std::vector<float> level;  // near the water; kNone elsewhere
    std::vector<float> depth;
    std::vector<float> shore;  // below 0: on land, so far from the water
    std::vector<vec2> flow;
    std::vector<float> fetch[8];  // how far the water goes toward each of eight sides, on a map of kFetch places
    TextureRef map;
};
const int kFetch = 256;
extern Lake g_lake;
bool FindLake(SceneGraph* scenegraph, const SnowGround& land);  // (true: it is another one)
void ClearLake();
// The surface there, of the map's own meshes (kNone: none)
float Surface(float x, float z, vec2* flow, bool* brook);
// Open water toward where the wind comes from
float Fetch(float x, float z, const vec2& wind);

// waves.cpp
void UpdateWaves(float seconds);
void ClearWaves();
// (how high the waves are at a place, of what is in each of the three pictures: long, middle, short)
vec3 Waves(float x, float z);

// ice.cpp
void UpdateIce(SceneGraph* scenegraph, const vec3& eye, float seconds);
void ClearIce();
float Cold();          // 0 .. 1
float IceAbout(float x, float z);
int Holes(vec4* to);   // at most 16: where it broke (x, z, how wide)

// near.cpp
void UpdateNear(SceneGraph* scenegraph, const SnowGround& land, Falling& falling, const vec3& eye, float seconds);
void ClearNear();

const int kNow = 128;  // the changing map: how high the waves are (long, middle, short), how thick the ice is
extern std::vector<vec4> g_now;

}  // namespace Water
