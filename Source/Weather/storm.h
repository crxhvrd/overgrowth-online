// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: what is between the ground and the clouds: lightning and its thunder, the fog of the low ground, a rainbow. Where and
// when it strikes comes from the map's seed and the forecast's clock: the same for every player. Shaders have the air from ClusterInfo
// (weather_air.glsl), the clouds the flashes in them (clouds.frag, LAY)
#pragma once

#include <Math/vec2.h>
#include <Math/vec3.h>
#include <Math/vec4.h>

#include <cstdint>
#include <functional>

class Camera;
class SceneGraph;
class Shaders;

namespace Weather {

// The sky as the storm needs it (LiveSky::Above)
struct Skies {
    double clock = 0.0;  // seconds, the same for every player where the weather changes by itself
    uint32_t seed = 0;
    float foot = 1000.0f;  // of the clouds, metres
    vec3 star = vec3(0.0f, 1.0f, 0.0f);  // toward the sun, under the horizon too
    std::function<float(const vec2&)> storm;  // how much of a storm there is over a place, 0 .. 1
};

// For ClusterInfo
struct Aloft {
    vec4 fog = vec4(0.0f, 0.0f, 0.05f, 0.0f);  // how thick on the low ground (a metre of it), how high that is, 1 / how fast it thins upward, the sun in it
    vec4 bow = vec4(0.0f, 0.0f, 0.0f, 0.0f);   // the sun's light, how much of a rainbow
    vec4 flash = vec4(0.0f, 1.0f, 0.0f, 0.0f); // toward the lightning, how much light of it the land gets
};
const Aloft& Up();

// (Weather::Clear and Weather::Fall call them)
void ClearStorm();
void SayFog(float fog);

// Once a frame, under a live sky, before the scene
void UpdateStorm(SceneGraph* scenegraph, const vec3& eye, float seconds, const Skies& skies);
// The two brightest flashes just now for the clouds' own pass: `flash_one`, `flash_two` (from the camera, how bright)
void SetFlashes(Shaders* shaders, const vec3& eye);
// Fog and rainbow before the sky and its clouds, right after them: the land has them by its own shader
void DrawAir(SceneGraph* scenegraph, Camera* camera);
// The lightning one sees under the clouds, after the scene
void DrawBolts(Camera* camera);

}  // namespace Weather
