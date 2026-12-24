// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the ground's finer relief about the camera (Source/Weather/rough.h). Its map: the land's height, how much stands on it
// there (metres), and how steep that is (x, z). `map`: how much of it stands out of the snow, -, 1 / its size, how far
// it is seen (0: none)
#ifndef WEATHER_ROUGH_GLSL
#define WEATHER_ROUGH_GLSL
uniform sampler2D tex41;

float RoughSeen(vec2 at, vec2 eye, vec4 map) { return map.w <= 0.0 ? 0.0 : map.x * (1.0 - smoothstep(0.62, 0.97, distance(at, eye) / map.w)); }

// Between its places a smooth surface, not a facet to each (a cubic B-spline of four looks)
vec4 RoughMap(vec2 at, vec4 map) {
    vec2 p = at * map.z * 1024.0 - 0.5, f = fract(p), i = p - f, g = 1.0 - f;
    vec2 w0 = g * g * g / 6.0, w1 = (4.0 - 6.0 * f * f + 3.0 * f * f * f) / 6.0, w3 = f * f * f / 6.0, w2 = 1.0 - w0 - w1 - w3;
    vec2 s = w0 + w1, a = (i - 0.5 + w1 / s) / 1024.0, b = (i + 1.5 + w3 / (1.0 - s)) / 1024.0;
    return mix(mix(textureLod(tex41, b, 0.0), textureLod(tex41, vec2(a.x, b.y), 0.0), s.x),
               mix(textureLod(tex41, vec2(b.x, a.y), 0.0), textureLod(tex41, a, 0.0), s.x), s.y);
}

// 0 .. 1 how much lower than what is about it: less of the sky is seen from there. `high`: how high it is itself
float RoughHollow(vec2 at, float high, vec4 map) {
    const float r = 0.11;
    float about = textureLod(tex41, (at + vec2(r, 0.04)) * map.z, 0.0).y + textureLod(tex41, (at + vec2(-0.04, r)) * map.z, 0.0).y +
                  textureLod(tex41, (at - vec2(r, 0.04)) * map.z, 0.0).y + textureLod(tex41, (at - vec2(-0.04, r)) * map.z, 0.0).y;
    return clamp((0.25 * about - high) / 0.014, 0.0, 1.0);
}

// How much higher what lies on the land there is seen (nothing for what is in the air)
float RoughLifts(vec3 at, vec2 eye, vec4 map) {
    float seen = RoughSeen(at.xz, eye, map);
    if (seen <= 0.0) {
        return 0.0;
    }
    vec4 here = textureLod(tex41, at.xz * map.z, 0.0);
    return here.y * seen * (1.0 - smoothstep(0.05, 0.35, at.y - here.x));
}
#endif
