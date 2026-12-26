// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the water of our own maps (docs_water_plan.md): lakes, rivers, brooks and the sea, for the game as well as for the eye.
//   lake.cpp   where it is, how deep, which way it runs, how far the wind comes over it
//   waves.cpp  the waves the wind makes
//   near.cpp   the water about the camera: what moves in it, rings, wakes, foam; what floats
//   ice.cpp    winter
#pragma once

#include <Math/vec2.h>
#include <Math/vec3.h>
#include <Math/vec4.h>

#include <vector>

class SceneGraph;
class Shaders;
class Falling;
class ASContext;
class EnvObject;
class Model;

namespace Water {

struct Spot {
    float level = 0.0f;      // the still surface
    float depth = 0.0f;      // from there to the land
    float shore = 0.0f;      // metres to the bank (at most some hundreds)
    vec2 flow = vec2(0.0f);  // the current, metres a second
    bool brook = false;
};

// Once a drawn frame
void Update(SceneGraph* scenegraph, Falling& falling, const vec3& eye);
// Once a step of the physics, before it
void Tick(SceneGraph* scenegraph, float seconds);
void Clear();

// Is there any on this map?
bool Any();
// The water over or under a place
bool At(float x, float z, Spot* spot);
// Which way the bank is
vec2 ToShore(float x, float z);
// The wind's waves there, over the still surface
float Wave(float x, float z);
// The waves that come in to the bank there (water_shore.glsl, ShoreWave), over the still surface
float Comes(float x, float z);
// How high the water stands or runs up just now by a lake, a river or the sea, a moment ago's wave with it (far below everything: none near)
float Washes(float x, float z);
// The still surface of the lake, river or sea nearest there, on dry land by it too (far below everything: none near)
float Still(float x, float z);
// Goes up by one each time it has been looked where the water is (0: not yet)
int Found();
// What somebody or something has stirred up there: x how high the water stands over its rest, y and z how fast it goes along x and z
// (false: nothing is known of the place, it is too far from the eye or no water)
bool Stirred(float x, float z, vec3* to);
// Where water was thrown up in this frame, and how much of it
struct Thrown {
    vec3 at;
    float size;
};
const std::vector<Thrown>& ThrownUp();
// The highest of `ground` and the water or ice there
float Top(float x, float z, float ground);
// Is that ground under open water (not a brook)? `top`: the ice's over it, if it carries (else far below everything)
bool Under(float x, float z, float ground, float* top);
// How high a brook's water stands there, in its banks too (far below everything: no brook)
float Brook(float x, float z);

// Metres of ice; what it carries it carries from kCarries on
const float kCarries = 0.045f;
float Ice(float x, float z);
// The ice's top where it carries, else far below everything
float IceTop(float x, float z);
// Goes up by one each time the ice has changed much
int IceState();
// Is it growing or melting just now (its thickness goes on and on; IceState only counts now and then)
bool IceMoves();

// Something strikes the water: drops fly, foam
void Splash(const vec3& at, const vec3& way, float size);

// For the shaders: ClusterInfo's water_near (1 / the near map's size, its middle x z, 1 if anything moves there)
vec4 Near();
// ... and its water_lake: where the map of the water begins, 1 / its size, how high its waves wash (below 0: none), how far under it the eye is
vec4 Shore(const vec3& eye);
// ... water_surf, water_takes and water_gives: the waves that come in to the bank (Data/GLSL/water_shore.glsl), and its colour. Each kind
// of water has its own; what rain washes into a river is seen in it
struct Look {
    vec4 surf, takes, gives;
};
const Look& Looks();
// Is this the thing the fine mesh goes with?
bool Fine(const EnvObject* object);
// The uniforms of envobject #WATER. `part`: 0 the map's own mesh, 1 the fine one about the camera
void SetUniforms(Shaders* shaders, int part);
// The fine mesh, if this map's water has one
Model* Grid();

void Register(ASContext* context);

}  // namespace Water
