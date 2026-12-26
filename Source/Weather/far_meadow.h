// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the picture of a turf that the land is drawn by where its grass is no longer (Data/GLSL/far_meadow.glsl)
#pragma once

#include <Math/vec4.h>

namespace FarMeadow {
// For the land's program in use: the picture and where it comes in, by how far the grass is drawn
void Set(float near_dist, float far_dist);
}  // namespace FarMeadow
