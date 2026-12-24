// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: grass that gives way. The ground about the camera is a field of springs, one each tenth of a metre: what stands there
// is bent over by the legs and bodies that go through it, swings back as they leave, lies where somebody trod or lay and gets up again
// slowly, and sways in the wake of whoever runs by. The shader (envobject.vert, weather_wind.glsl: BladeBend) bends each blade by the spring
// at its foot, and by the wind; so does ray tracing (sway.cpp). Each player's own: only looks.
#pragma once

#include <Math/vec2.h>
#include <Math/vec3.h>
#include <Math/vec4.h>

class SceneGraph;

namespace Weather {

// Once a frame
void UpdateMeadow(SceneGraph* scenegraph, const vec3& eye);
void ClearMeadow();
// 1 / the map's size, where the eye is (x, z), 1 if any of it is bent (the map is at TEX_MEADOW)
vec4 Meadow();
// How the grass at a place is pushed over: which way (x, z), how far its end is turned from upright (radians)
vec2 Pushed(float x, float z);

}  // namespace Weather
