// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the snow on a lake's ice. The layer of snow (envobject.vert, SNOW_SHELL) and the ice under it (water_look.glsl) both ask
// here how much of it is gone, so that one ends where the other begins
#ifndef WATER_ICE_SNOW_GLSL
#define WATER_ICE_SNOW_GLSL

// Metres of it that are not there: thin snow gives way to the ice, in patches
float IceSnowThins(vec2 at) {
    return 0.030 + 0.012 * (sin(at.x * 0.9 + 1.7 * sin(at.y * 0.53)) + sin(at.y * 1.1 + 1.9 * sin(at.x * 0.61 + 2.0)));
}

// How white what is left of it is, `over` metres
float IceSnowWhite(float over) { return smoothstep(0.004, 0.030, over); }

#endif
