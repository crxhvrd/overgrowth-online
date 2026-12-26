// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: light that goes into a thing and comes out somewhere else: beside where it went in (snow, moss), on the other side
// (leaves), or from its depth (ice, waves). All of it is worked out where the thing is drawn: the picture has light and shine in one,
// so nothing can be blurred over it afterwards. For envobject.frag, water_look.glsl and rt_hit.glsl
#ifndef LIGHT_THROUGH_GLSL
#define LIGHT_THROUGH_GLSL

// How far round a thing the sun's light spreads inside it, for red, green and blue (as cosines past the edge of the lit side).
// Ice takes the red out of light on its way, so what comes far through snow is blue; through moss, green
const vec3 kSnowSpread = vec3(0.125, 0.150, 0.185);  // (0.10/0.15/0.24: a slope just past the sun was a bright blue stain)
const vec3 kMossSpread = vec3(0.18, 0.26, 0.08);

// What that adds to the sun on a surface at `ndl` (the angle's cosine) and takes from it: as much light as before, spread wider
vec3 SunSpread(float ndl, vec3 wide) {
    vec3 round = 1.0 + wide;
    return max(vec3(0.0), ndl + wide) / (round * round) - max(0.0, ndl);
}

// A hollow in snow, `hollow` of its sky shut out: its white walls light each other, blue last of all to be lost
vec3 SnowHollow(float hollow) {
    return (1.0 - hollow) / (1.0 - vec3(0.22, 0.36, 0.56) * hollow);
}

// Snow looked at against a low sun: its grains send light on more than back. `against`: the cosine between the look and the sun
float SnowOnward(float against, float nv) {
    float on = max(0.0, against), low = 1.0 - nv;
    return 0.30 * on * on * on * on * low * low;
}

// How much of the sun a leaf lets through to the eye. `side`: the sun's cosine on the side one sees (below 0 it is behind the leaf)
float LeafLets(float side, float against) {
    float on = max(0.0, against);
    return 0.40 * (1.35 - 0.70 * smoothstep(-0.5, 0.5, side)) + 1.3 * on * on * on * on;
}

// Light that has gone down `path` metres of ice
vec3 IceLeaves(float path) { return exp(-vec3(1.60, 0.52, 0.36) * path); }

// A wave with the sun behind it: the light that comes in at its back and out toward the eye. `slope`: the water's, `look`: from the eye
float WaveLets(vec2 slope, vec3 look, vec3 sun) {
    float on = max(0.0, dot(look, sun)), rises = dot(slope, sun.xz) / max(0.05, length(sun.xz));
    return on * on * on * smoothstep(0.06, 0.55, rises);
}

#if defined(PLANT) && !defined(DETAIL_OBJECT) && !defined(SIMPLE_SHADOW) && defined(FRAGMENT_SHADER)
#define CROWN_LIGHT
// Is a place in the sun, by the shadow maps (one look)
float InSun(sampler2DShadow map, vec3 at) {
    for (int i = 0; i < 4; ++i) {
        vec4 c = shadow_matrix[i] * vec4(at, 1.0);
        if (length(c.xy - vec2(0.5)) < 0.47) {
            c.xy = c.xy * 0.5 + 0.5 * vec2(float(i & 1), float(i >> 1));
            return textureProjLod(map, c, 0.0);
        }
    }
    return 1.0;
}

// The sun that reaches a shaded leaf through those over it: is it lit half a metre further out, or two, or four
float CrownLight(sampler2DShadow map, vec3 at, vec3 sun) {
    return 0.44 * InSun(map, at + sun * 0.5) + 0.30 * InSun(map, at + sun * 1.8) + 0.22 * InSun(map, at + sun * 4.0);
}
#endif

#endif
