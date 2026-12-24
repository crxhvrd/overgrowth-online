// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: how foam looks from near by: bubbles that thin out into a net, and that into threads that break
#ifndef WATER_FOAM_GLSL
#define WATER_FOAM_GLSL

vec2 FoamPoint(vec2 i) { return fract(sin(vec2(dot(i, vec2(127.1, 311.7)), dot(i, vec2(269.5, 183.3)))) * 43758.5453); }

// 0 on the threads between the holes
float FoamNet(vec2 p) {
    vec2 i = floor(p), f = p - i;
    float a = 9.0, b = 9.0;
    for (int z = -1; z <= 1; ++z) {
        for (int x = -1; x <= 1; ++x) {
            vec2 g = vec2(float(x), float(z)), o = g + FoamPoint(i + g) - f;
            float d = dot(o, o);
            b = d < a ? a : min(b, d);
            a = min(a, d);
        }
    }
    return sqrt(b) - sqrt(a);
}

// 0 .. 1 of the place is white, `much` of it about. `fine`: 0 so far off that one sees no holes
float FoamLace(float much, vec2 at, float bent, float fine) {
    if (much <= 0.01) {
        return 0.0;
    }
    float far = 0.85 * smoothstep(0.12, 1.0, much);  // (as much white as there is near by, evenly)
    if (fine <= 0.0) {
        return far;
    }
    vec2 p = at + 0.42 * vec2(noise(at * 0.8 + bent * 0.3), noise(at * 0.8 + 17.0)) + 0.15 * vec2(noise(at * 2.9), noise(at * 2.9 - 9.0)) + 0.045 * vec2(noise(at * 9.0), noise(at * 9.0 + 5.0));
    // (holes of three sizes over each other: a thread is whole only where theirs meet)
    float holes = 0.44 * FoamNet(p * 1.25) + 0.33 * FoamNet(p * 3.1 + 3.7) + 0.23 * FoamNet(p * 8.3 - 5.1);
    holes += 0.05 * noise(at * 21.0) + 0.06 * noise(at * 1.7 - 4.0);
    float at_most = mix(0.015, 0.60, pow(much, 1.25)), white = 1.0 - smoothstep(at_most - 0.08, at_most + 0.13, holes);
    white *= mix(0.55, 0.95, much) * smoothstep(0.0, 0.18, much);
    return mix(far, white, fine);
}
#endif
