// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the fog as a volume (Data/GLSL/weather_fog.frag): cells before the camera, each with its share of the fog and of the sun
// (traced, or by the shadow maps), so that trees, hills and clouds cast their shadows through it. The scene, the sky and the water look it up
// (weather_air.glsl). Views without one (a reflection's capture, several screens) keep the plain fog

#pragma once

#include <Math/vec4.h>

class Camera;
class SceneGraph;

namespace Weather {

// For the scene about to be drawn: 1 / its size and whether it has the volume (0: the plain fog). `one_screen`: the view that is seen, alone
vec4 FogVolume(bool one_screen, float width, float height);
// Filled, after the scene's shadows are known and before anything looks it up
void FillFog(SceneGraph* scenegraph, Camera* camera);
// The same for a pass of its own (weather_sky.frag)
vec4 FogVolume();
void ClearFog();

}  // namespace Weather
