// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: grass, near and far. GrassTone is the colour of a blade of it, the tufts' own (envobject #DETAIL_OBJECT) and the
// land's where no tuft is drawn any more (user 12-25: "it looks bald with no grass"): there the land is seen as a layer of turf that
// stands on it, so one looks at the tufts' tops from low down and between them from above, with the same light in it as in the real ones.
// tex44 (Source/Weather/far_meadow.cpp): x how high the turf stands, y each tuft's own tone, z how open to the sky it is there
#ifndef FAR_MEADOW_GLSL
#define FAR_MEADOW_GLSL

// `soil`: the ground's colour under it; `up`: 0 at the root .. 1 at the tip; `drift`: -1 .. 1, its place's own tone
vec3 GrassTone(vec3 color, vec3 soil, float up, float drift, float leafy) {
    // (living green has next to no blue in it; straw and seed heads have: without it they went orange)
    float living = clamp((color.g / max(color.r, 0.001) - 1.0) * 7.0, 0.0, 1.0);
    if (leafy > 0.5) {
        color = LeafGreen(color * vec3(0.52, 0.61, 0.35));
    } else {
        color *= mix(vec3(0.70, 0.72, 0.66), vec3(0.80, 0.76, 0.40), living);
        color = GrassGreen(color);
    }
    // (no two square metres of a meadow alike: tone drifts over it, blades are in each other's shade at the root and gone dry at the tip;
    // the root comes out of its own soil: black feet stood on pale sand)
    color *= (1.0 + 0.30 * drift) * mix(0.60, 1.05, smoothstep(0.0, 0.55, up));
    color = mix(soil * 0.62, color, smoothstep(-0.05, 0.38, up));
    float dry_tip = (1.0 - leafy) * living * smoothstep(0.35, 1.0, up) * clamp(0.28 + 0.65 * drift, 0.0, 0.62);
    color = mix(color, dot(color, vec3(0.3, 0.6, 0.1)) * vec3(1.34, 1.17, 0.50), dry_tip);
    #if defined(PBR)
        // (the seasons: bright new green, yellow at the end of summer, dull in autumn; dead in winter: pale straw)
        color *= mix(vec3(1.0), vec3(1.04, 1.10, 0.84), season_now.x * living * smoothstep(0.05, 0.6, up));
        float withers = (1.0 - 0.6 * leafy) * living * clamp(season_now.y * (0.60 + 0.7 * drift + 0.35 * up), 0.0, 0.90);
        color = mix(color, dot(color, vec3(0.3, 0.6, 0.1)) * vec3(1.46, 1.13, 0.50), withers);
        color = mix(color, dot(color, vec3(0.3, 0.6, 0.1)) * vec3(1.24, 1.04, 0.48), living * season_now.z * clamp(0.40 + 0.5 * drift, 0.0, 0.8));
        color = mix(color, dot(color, vec3(0.3, 0.6, 0.1)) * vec3(1.42, 1.13, 0.72), 0.92 * snow_now.w);
    #endif
    return color;
}

// (not on what is only drawn about the eye: those have the 32 pictures a program may have already)
#if defined(TERRAIN) && defined(DETAILMAP4) && !defined(DETAIL_OBJECT) && !defined(SNOW_SHELL) && !defined(SAND_SHELL) && !defined(ROUGH_SHELL)
    #define FAR_MEADOW
    uniform sampler2D tex44;
    uniform vec4 far_meadow;  // x 1 / how wide its picture is, metres; y how tall the turf stands; z, w from where to where it comes in

    struct MeadowSeen {
        float up, drift, lit;
    };

    // `at`: the place on the land; `n` its normal; `dir`: from the eye to it; `dx`, `dy`: the place's change from pixel to pixel
    MeadowSeen LookAtMeadow(vec2 at, vec3 n, vec3 dir, vec3 sun, vec2 dx, vec2 dy) {
        MeadowSeen seen;
        float scale = far_meadow.x;
        // the way of the look through the turf, from its top down to the land
        float down = max(0.02, -dot(dir, n));
        vec2 way = (dir + n * down).xz * (far_meadow.y / down);
        way *= min(1.0, 2.2 / max(length(way), 0.001));
        float size = float(textureSize(tex44, 0).x) * scale;
        // (as sharp as the narrower side of a pixel on it allows, to four times: a meadow is looked along)
        float wide = max(length(dx), length(dy)), narrow = min(length(dx), length(dy));
        float lod = max(0.0, log2(max(max(narrow, wide * 0.25), 1e-6) * size));
        const int kSteps = 7;
        float high = 0.0, before = 1.0, over = 1.0;
        vec2 there = at;
        for (int i = 1; i <= kSteps; ++i) {
            float ray = 1.0 - float(i) / float(kSteps);
            high = textureLod(tex44, (at - way * ray) * scale, lod).x;
            float gap = ray - high;
            if (gap <= 0.0) {
                float back = clamp(over / max(over - gap, 0.0001), 0.0, 1.0);
                there = at - way * mix(before, ray, back);
                break;
            }
            before = ray;
            over = gap;
        }
        vec4 turf = textureGrad(tex44, there * scale, dx * scale, dy * scale);
        // the same picture several times as large, turned: clumps, and patches of a field, where tufts are smaller than a pixel
        // (never so sharp that the blades of its tufts are seen: metres wide, a hill was full of stars)
        mat2 turned = mat2(0.80, 0.60, -0.60, 0.80);
        float s1 = scale / 4.7, s2 = scale / 21.0;
        float lod1 = max(1.9, lod - 2.23), lod2 = max(3.2, lod - 4.39);
        vec4 clumps = textureLod(tex44, turned * at * s1, lod1);
        vec4 patches = textureLod(tex44, at.yx * s2 + 0.37, lod2);
        seen.up = clamp(turf.x + 1.10 * (clumps.x - 0.42) + 0.90 * (patches.x - 0.42) + 0.06, 0.0, 1.0);
        seen.drift = clamp(0.5 * noise(at * 0.21) + 1.0 * (turf.y - 0.5) + 0.9 * (clumps.y - 0.5) + 0.9 * (patches.y - 0.5), -1.0, 1.0);
        // the tufts' shade on each other
        vec2 toward = sun.xz / max(sun.y, 0.30);
        float shade = textureLod(tex44, (there + toward * 0.22) * scale, lod).x - turf.x - 0.10;
        float shade_wide = textureLod(tex44, turned * (at + toward * 0.9) * s1, lod1).x - clumps.x;
        seen.lit = (1.0 - 0.55 * clamp(shade * 2.2, 0.0, 1.0)) * (1.0 - 0.55 * clamp(shade_wide * 1.8, -0.35, 1.0)) * mix(0.62, 1.12, turf.z) * 1.22;
        return seen;
    }
#endif
#endif
