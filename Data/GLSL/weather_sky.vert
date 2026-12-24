#version 150
#extension GL_ARB_shading_language_420pack : enable
// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: weather_sky.frag's
in vec2 corner;
#if defined(BOLT)
uniform mat4 view_proj;
uniform vec3 eye;
uniform float pixel;  // a pixel's width a metre away
in vec4 bolt_from;    // where; how wide
in vec4 bolt_to;      // where; how bright
out float across;
out float high;
flat out float bright;

void main() {
    vec3 at = corner.y < 0.0 ? bolt_from.xyz : bolt_to.xyz, look = at - eye;
    float away = max(length(look), 1.0), wide = max(bolt_from.w, 1.1 * pixel * away);  // (never thinner than it can be drawn: fainter instead)
    // (level, the same at both ends of each piece: they join without spikes)
    vec3 side = normalize(vec3(look.z, 0.0, -look.x) + vec3(1e-4));
    across = corner.x * 5.0;
    high = at.y;
    bright = bolt_to.w * min(1.0, 1.6 * bolt_from.w / wide) * exp(-away * 0.00016);
    gl_Position = view_proj * vec4(at + side * across * wide, 1.0);
}
#else
void main() {
    gl_Position = vec4(corner, 0.5, 1.0);
}
#endif
