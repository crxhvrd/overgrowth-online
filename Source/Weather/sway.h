// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: how whole plants lean in the wind (weather_wind.glsl, WindLean, is its twin: the picture's). Each leans about its foot,
// further the higher up, all parts of a tree alike: a trunk, its boughs and its leaves are objects of their own. A lean is a shear, so ray
// tracing has it exactly, in the instance's transform.
#pragma once

#include <Math/vec2.h>
#include <Math/vec3.h>
#include <Math/vec4.h>

#include <string>

class Model;

namespace Weather {

const float kSwaysWithin = 160.0f;  // (metres from the eye; farther, it is under a pixel or two)

// Is this object the wood of one of the generated woods' trees? (Its leaves are plants by their own shader)
bool TreeWood(const std::string& object_path);
// Where an object's plant stands, in its model's space, and how tall that plant is (w): a tree's for a part of it, else its own box's
vec4 Foot(const std::string& object_path, const Model& model);
// Is there a wind to lean in?
bool Blows();
// How far a plant leans, sideways (x, z) for each metre above its foot
vec2 Lean(const vec3& foot, float height, float time, const vec3& eye);
// How a clump of grass bends (WindBlade's twin, the bend of a blade as one slant: right at its foot, a hand's width off at most at the tip):
// sideways (x, z) and down (y), for each metre above its foot
vec3 BladeLean(const vec3& foot, float time);
void LeanBlade(float* transform, const vec3& lean);
// A column-major transform with that lean in it
void LeanTransform(float* transform, const vec2& lean, float foot_height);

}  // namespace Weather
