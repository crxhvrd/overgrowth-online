// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the greens of all plants as one family (user 12-24: "trees, small trees and grass have differently saturated greens").
// Their pictures come from many hands: a sapling's leaves had a twentieth as much blue as green and looked neon beside the olive crowns.
// Each living green is drawn toward one and the same, as bright as it was; what is brown, straw, a flower or bark stays as it is.
// For envobject.frag (#PLANT) and rt_hit.glsl, before season and tint
#ifndef PLANT_GREEN_GLSL
#define PLANT_GREEN_GLSL

// `to`: how much red and blue there is for each part of green; `much`: how far it goes there, 0 .. 1
vec3 PlantGreen(vec3 color, vec2 to, float much) {
    float living = smoothstep(1.0, 1.18, color.g / max(color.r, 0.001)) * smoothstep(1.05, 1.5, color.g / max(color.b, 0.001));
    float bright = dot(color, vec3(0.3, 0.6, 0.1));
    return mix(color, vec3(to.x, 1.0, to.y) * (bright / (0.3 * to.x + 0.6 + 0.1 * to.y)), much * living);
}

// (the meadow's own colour, sunlit tips and all, as it reaches the screen: crowns had a third of its blue there, user 12-24 "should match color of the grass")
vec3 LeafGreen(vec3 color) { return PlantGreen(color, vec2(0.90, 0.40), 0.85); }
vec3 LeafThrough(vec3 color) { return PlantGreen(color, vec2(0.90, 0.36), 0.85); }
// A level's tint of a tree: how bright it makes it, and a quarter of its hue (they took the blue out again); a brown one as it is.
// (the big ferns' picture is nearly black and the levels tint it three times as bright, more red than blue: a yellow fern beside mint ones)
vec3 LeafTint(vec3 tint) {
    float own = max(tint.r, tint.g) > 1.4 ? 0.0 : mix(0.25, 1.0, smoothstep(1.08, 1.3, tint.r / max(tint.g, 0.001)));
    return mix(vec3(dot(tint, vec3(0.3, 0.6, 0.1))), tint, own);
}
vec3 GrassGreen(vec3 color) { return PlantGreen(color, vec2(0.76, 0.26), 0.60); }

#endif
