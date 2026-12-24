// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: waves that come in to the bank, for the water (its mesh and its look) and for the beach they wet. All of it follows
// from how far the bank is, so that they come in along it however it bends.
// `surf` (ClusterInfo's water_surf): how high they are, how big (1: the sea's), how many have come in so far, how high they run up the bank
#ifndef WATER_SHORE_GLSL
#define WATER_SHORE_GLSL

// They don't come in a straight line, nor are two of them alike. (Along the beach they arrive about together: much more of this, and the foam
// shows here first and there seconds later, as if the picture lagged)
float ShoreBends(vec2 q) { return 0.05 * sin(q.x * 0.061 + 2.1 * sin(q.y * 0.037)) + 0.05 * sin(q.y * 0.071 + 1.7 * sin(q.x * 0.043)); }
float ShoreWinds(vec2 q, float s) { return s + smoothstep(1.0, 14.0, s) * (0.9 * sin(q.x * 0.13 + 1.2 * sin(q.y * 0.09)) + 0.7 * sin(q.y * 0.17 - 1.1 * sin(q.x * 0.11))); }
float ShoreSize(float n, vec2 q) { return 0.44 + 0.28 * (0.5 + 0.5 * sin(n * 2.39)) + 0.28 * (0.5 + 0.5 * sin(q.x * 0.093 + q.y * 0.084 + n * 1.9)); }
// (it runs up in tongues)
float ShoreTongues(float n, vec2 q) {
    return ShoreSize(n, q) * (1.0 + 0.17 * sin(q.x * 0.83 + 1.3 * sin(q.y * 0.61 + n) + n * 2.1) + 0.14 * sin(q.y * 1.07 + 1.1 * sin(q.x * 0.9 - n) + n * 1.3) + 0.07 * sin(q.x * 2.3 - q.y * 1.9 + n * 4.1));
}

// Up the bank and back: x how high it stands there now, y how high it has been a moment ago, z since when it goes back, 0 .. 1 (0: it comes)
vec3 ShoreRun(vec2 at, vec4 surf) {
    vec2 q = at / surf.y;
    float p = surf.z + ShoreBends(q) - 0.5, n = floor(p), u = p - n;
    float size = ShoreTongues(n, q), up = smoothstep(0.0, 0.28, u) * smoothstep(1.0, 0.34, u);
    float top = max(size * (u < 0.31 ? up : 1.0), ShoreTongues(n - 1.0, q) * (1.0 - u));
    return vec3(size * up, top, smoothstep(0.30, 1.0, u)) * vec3(surf.ww, 1.0);
}

// A place in the water, `shore` metres from the bank (below 0: on it): x its height, y foam
vec2 ShoreWave(vec2 at, float shore, vec4 surf) {
    float s = max(0.0, shore) / surf.y;
    if (surf.x <= 0.0 || s > 64.0) {
        return vec2(0.0);
    }
    vec2 q = at / surf.y;
    // (the shallower, the slower: they crowd together)
    float p = log(1.0 + 0.0583 * ShoreWinds(q, s)) / 0.35 + surf.z + ShoreBends(q), n = floor(p), x = p - n - 0.5;
    float size = ShoreSize(n, q), grows = smoothstep(62.0, 13.0, s) * mix(0.18, 1.0, smoothstep(0.0, 8.5, s));
    float where = s + 2.2 * sin(q.x * 0.21 + q.y * 0.17 + n * 3.1);
    float broken = smoothstep(11.5, 7.0, where), leans = smoothstep(20.0, 9.0, where);
    // (their front gets steep, then it falls over)
    float w = x < 0.0 ? mix(0.15, 0.050, leans) : mix(0.15, 0.21, broken);
    float high = surf.x * grows * (size * exp(-x * x / (w * w)) - 0.145);  // (between two of them it is the same for both: no step there)
    float strong = smoothstep(0.06, 0.62, surf.x * size) * smoothstep(-0.5, 2.5, s);
    float foam = broken * smoothstep(-0.085, -0.02, x) * exp(-max(0.0, x) * 4.4) * smoothstep(0.5, 0.3, x) * 1.05;
    foam += (1.0 - broken) * smoothstep(17.0, 10.5, where) * exp(-(x + 0.01) * (x + 0.01) / 0.0009) * 0.75;
    float stays = 0.17 * smoothstep(12.0, 5.0, s) * smoothstep(0.06, 0.62, surf.x * 0.72) * smoothstep(-0.5, 2.5, s);  // what they all leave between them
    return vec2(high + ShoreRun(at, surf).x * smoothstep(7.0, 0.0, s), foam * strong + stays);
}
#endif
