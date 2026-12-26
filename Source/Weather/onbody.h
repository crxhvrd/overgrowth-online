// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: what the weather leaves on a character (user 12-23). Rain soaks it from the top down, and it dries slowly; snow settles
// on what faces up, more on one that stands still, and moving shakes it off or its warmth melts it (which wets it); one that fell into the
// snow or rolls in it keeps it where each part of it touched; legs take their own from puddles and deep snow. Nothing falls on it under a roof, less under a tree. Each player's
// own game works it out: nothing is sent. Drawn by weather_body.glsl (envobject.frag, #CHARACTER)
#pragma once

#include <Math/vec3.h>
#include <Math/vec4.h>

#include <vector>

class Falling;
class Model;
class SceneGraph;
class Shaders;
class SnowGround;

namespace Weather {

struct OnBody {
    float soak = 0.0f;       // 0 dry .. 1 dripping
    float snow = 0.0f;       // on what faces up
    // By bone, the snow it touched: how much (w), and towards which side of the model as it stands (as long as w: all of it on that side)
    std::vector<vec4> touched;
    float held = 0.0f;       // of that, all in all
    // By bone, how far water has wetted it, a plane through the model as it stands: which way is up out of the water (as long as that part is
    // wet still, 0 .. 1), and how far along that the water came. It stays where it was as he moves
    std::vector<vec4> washed;
    float dripping = 0.0f;   // of that, all in all
    // By bone, the sand and the mud on it, as `touched`; on the legs, what is thrown up as he runs. Water takes it off, rain slowly
    std::vector<vec4> sandy, muddy;
    float sand = 0.0f, mud = 0.0f;  // of that, all in all
    float legs_sand = 0.0f, legs_mud = 0.0f;
    vec3 sand_color = vec3(0.30f, 0.24f, 0.16f);  // of the ground he had it from
    float fresh = 0.0f;      // the mud: 1 wet .. 0 dried
    float legs_wet = 0.0f, legs_snow = 0.0f;
    float open = 1.0f;       // how much of what falls gets to it
    float rained = 0.0f;     // how hard it rains on it now
    float drips_next = 0.0f, falls_next = 0.0f;
    float known = 0.0f;      // seconds
    unsigned seen = 0;
};

// Once a frame, after what falls and what lies
void UpdateBodies(SceneGraph* scenegraph, Falling& falling, const SnowGround& snow, const vec3& eye, float seconds);
void ClearBodies();
// Is what a foot throws up there ours (sand, mud, snow): the game's own puff is not wanted
bool OwnPuffs(const SceneGraph* scenegraph, const vec3& at);
// For the draw of the character with that id (-1: none's)
void SetBody(Shaders* shaders, int character, const Model& model);
// `touched`, `washed`, `sandy` and `muddy` of that one, in turn, for as many bones
const int kBoneTexels = 4;
void CopyTouched(int character, vec4* to, size_t bones);
// How wet its hair is at that bone, 0 .. 1: rained on, washed, muddy
float Soaked(int character, size_t bone);

}  // namespace Weather
