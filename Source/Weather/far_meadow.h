// Copyright (c) 2026 crxhvrd
// SPDX-License-Identifier: GPL-3.0-only
// GNU GPL version 3 with additional permissions: see LICENSES/README.md
//
// Overgrowth Online: the picture of a turf that the land is drawn by where its grass is no longer (Data/GLSL/far_meadow.glsl)
#pragma once

#include <Math/vec4.h>

namespace FarMeadow {
// For the land's program in use: the picture and where it comes in, by how far the grass is drawn
void Set(float near_dist, float far_dist);
}  // namespace FarMeadow
