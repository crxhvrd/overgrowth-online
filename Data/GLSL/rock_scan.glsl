// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the skin of the rocks on our own maps (envobject #ROCK #NATURAL #PBR): a scan of a rock face laid on them from
// three sides by the place in the world, not by their models' uvs, which stretch it on the big ones. So its grain is as large on a
// cliff as on the boulder below it, and it goes on from one piece to the next. The model keeps its own shape, shades and tint.
// Pictures: Source/Graphics/pbr_material.cpp's BindRockScan
#ifndef ROCK_SCAN_GLSL
#define ROCK_SCAN_GLSL

const float kRockFace = 1.0 / 5.4;   // (turns of the picture a metre: a cliff, a big rock)
const float kRockStone = 1.0 / 1.4;  // (a stone one could lift)
const float kRockBroad = 0.23;       // (the same again, this much larger: what is seen of it from afar)

// How much each side shows: x and z its walls, y its top
vec3 RockSides(vec3 n) {
    vec3 w = n * n;
    w *= w;
    w /= max(w.x + w.y + w.z, 1e-6);
    w = max(w - 0.06, vec3(0.0));
    return w / max(w.x + w.y + w.z, 1e-6);
}

// The picture's own way up is the world's; `side` moves each wall's elsewhere in it
vec2 RockAt(vec3 at, int side) {
    return side == 0 ? vec2(at.z, -at.y) + 1.7 : side == 1 ? vec2(at.x, -at.z) : vec2(at.x, -at.y) - 2.9;
}

// The warm grey of the stone on these maps (the game's lichen is violet and blue: a trace of it left)
vec3 RockTone(vec3 color) {
    float stone = dot(color, vec3(0.3, 0.6, 0.1));
    return mix(stone * vec3(1.05, 1.0, 0.90), min(color, color.ggg * vec3(1.15, 1.0, 0.98)), 0.40);
}

#if defined(SCANNED_ROCK)
uniform sampler2D tex45;  // the scan's colour, its normals, and occlusion, roughness and height (alpha)
uniform sampler2D tex46;
uniform sampler2D tex47;
uniform vec4 rock_scan;   // its mean colour

struct RockSeen {
    vec3 shade;  // its colour, by its mean
    vec3 n;
    float open, rough;
};

RockSeen LookAtRock(vec3 at, vec3 n, float turns, float away) {
    vec3 sides = RockSides(n), slope = vec3(0.0);
    vec3 at_dx = dFdx(at) * turns, at_dy = dFdy(at) * turns;
    vec4 shade = vec4(0.0);
    vec2 stuff = vec2(0.0);
    at *= turns;
    // (its grain is gone long before the rock is out of sight)
    float near_by = 1.0 - smoothstep(18.0, 26.0, away * turns);
    for (int i = 0; i < 3; ++i) {
        if (sides[i] <= 0.0) {
            continue;
        }
        vec2 uv = RockAt(at, i), dx = RockAt(at_dx, i) - RockAt(vec3(0.0), i), dy = RockAt(at_dy, i) - RockAt(vec3(0.0), i);
        vec3 across = i == 0 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0), up = i == 1 ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0);
        vec2 broad_uv = uv * kRockBroad + 0.37;
        vec3 broad = textureGrad(tex45, broad_uv, dx * kRockBroad, dy * kRockBroad).xyz / rock_scan.xyz;
        vec3 broad_n = UnpackTanNormal(textureGrad(tex46, broad_uv, dx * kRockBroad, dy * kRockBroad));
        vec3 grain = vec3(1.0), grain_n = vec3(0.0, 0.0, 1.0);
        vec4 made = vec4(1.0, 0.80, 0.0, 0.5);
        if (near_by > 0.0) {
            grain = mix(grain, textureGrad(tex45, uv, dx, dy).xyz / rock_scan.xyz, near_by);
            grain_n = mix(grain_n, UnpackTanNormal(textureGrad(tex46, uv, dx, dy)), near_by);
            made = mix(made, textureGrad(tex47, uv, dx, dy), near_by);
        }
        // (where two sides meet the higher of them shows)
        float w = sides[i] * mix(1.0, 0.25 + 1.5 * made.a, 4.0 * sides[i] * (1.0 - sides[i]));
        shade += vec4(grain * mix(vec3(1.0), broad, 0.70), 1.0) * w;
        stuff += made.xy * w;
        vec2 lean = grain_n.xy / max(grain_n.z, 0.35) * 1.15 + broad_n.xy / max(broad_n.z, 0.35) * 0.80;
        slope += (across * lean.x + up * lean.y) * w;
    }
    float all = 1.0 / max(shade.w, 1e-4);
    slope *= all;
    RockSeen seen;
    seen.shade = shade.xyz * all;
    seen.open = stuff.x * all;
    seen.rough = stuff.y * all;
    seen.n = normalize(n + slope - n * dot(n, slope));
    return seen;
}
#endif

#endif
