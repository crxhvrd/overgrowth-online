// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: a front crossing the sky (Source/Weather/fronts.h). Tools/clouds compiles this as C++ too: see clouds.glsl.
// front: the way it goes (x, z), how far it has come along that from the map's middle, 1 / its width in metres (0: no front)

// How much of the new weather has come to `at`
float front_passed(vec4 front, vec2 at) {
    float along = at.x * front.x + at.y * front.y, across = at.x * front.y - at.y * front.x;
    along += 900.0 * sin(across * 0.00038) + 420.0 * sin(across * 0.00103 + 1.7);  // (no ruler drew it)
    return clamp((front.z - along) * front.w + 0.5, 0.0, 1.0);
}

// How far the old clouds are dissolved there, and how far the new ones have yet to gather (the two overlap)
vec2 front_gone(vec4 front, vec2 at) {
    float passed = front_passed(front, at);
    return vec2(smoothstep(0.1, 1.0, passed), 1.0 - smoothstep(0.0, 0.9, passed));
}
