// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the map of the snow about the camera (Source/Weather/snow.h; weather_snow.glsl)
#ifndef WEATHER_SNOW_MAP_GLSL
#define WEATHER_SNOW_MAP_GLSL
uniform sampler2D tex31;

// The map between its places as a smooth surface, not a facet to each (a cubic B-spline of four looks)
vec4 SnowMap(vec2 at, float to_map) {
    vec2 p = at * to_map * 1024.0 - 0.5, f = fract(p), i = p - f, g = 1.0 - f;
    vec2 w0 = g * g * g / 6.0, w1 = (4.0 - 6.0 * f * f + 3.0 * f * f * f) / 6.0, w3 = f * f * f / 6.0, w2 = 1.0 - w0 - w1 - w3;
    vec2 s = w0 + w1, a = (i - 0.5 + w1 / s) / 1024.0, b = (i + 1.5 + w3 / (1.0 - s)) / 1024.0;
    return mix(mix(textureLod(tex31, b, 0.0), textureLod(tex31, vec2(a.x, b.y), 0.0), s.x),
               mix(textureLod(tex31, vec2(b.x, a.y), 0.0), textureLod(tex31, a, 0.0), s.x), s.y);
}

#endif
