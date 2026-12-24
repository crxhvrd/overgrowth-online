// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: what the water does to other things (envobject.frag): banks and rocks wet from it, and the look from under it. ClusterInfo's
// water_lake: where the map of the water begins, 1 / its size, how high its waves wash (below 0: there is none), how far under it the eye is
#ifndef WATER_NEAR_GLSL
#define WATER_NEAR_GLSL
#if defined(WATER) && defined(NATURAL) && !defined(PARTICLE) && !defined(SIMPLE_WATER) && !defined(ALBEDO_ONLY) && !defined(DEPTH_ONLY)
    #define LIVE_WATER
    #include "water_look.glsl"
#elif defined(NATURAL) && defined(PBR) && !defined(DEPTH_ONLY) && !defined(PARTICLE) && !defined(SKY) && !defined(PLANT) && !defined(ITEM) && !defined(CHARACTER)
    #define WATER_WETS
    #include "water_shore.glsl"
    #include "water_foam.glsl"
    uniform sampler2D tex34;
    uniform sampler2D tex39;
#endif
#if !defined(DEPTH_ONLY)

vec2 PuddleMoved(vec2 at) {
#if defined(WATER_WETS)
    vec2 off = abs(at - water_near.yz);
    float far = max(off.x, off.y);
    return far >= water_near.w ? vec2(0.0) : -textureLod(tex39, at * water_near.x, 0.0).yz * smoothstep(water_near.w, water_near.w - 3.0, far);
#else
    return vec2(0.0);
#endif
}

// 1 where a lake or a stream stands over it: no rain falls there, and no puddles stand
float WaterCovers(vec3 at) {
#if defined(WATER_WETS)
    if (water_lake.z >= 0.0) {
        vec4 map = textureLod(tex34, (at.xz - water_lake.x) * water_lake.y, 0.0);
        return smoothstep(-0.01, 0.05, map.x - at.y) * smoothstep(-2.0, -1.0, map.y);
    }
#endif
    return 0.0;
}

void WaterWets(inout vec3 color, inout float roughness, vec3 at, float soaks) {
#if defined(WATER_WETS)
    if (water_lake.z < 0.0) {
        return;
    }
    vec4 map = textureLod(tex34, (at.xz - water_lake.x) * water_lake.y, 0.0);
    if (map.y < -10.0) {
        return;
    }
    // (up to where the waves come, and a little farther where the earth draws it up)
    float over = at.y - map.x + 0.05 * noise(at.xz * 2.3) + 0.03 * noise(at.xz * 7.0);
    float wet = (1.0 - smoothstep(water_lake.z * 0.6 + 0.02, water_lake.z * 1.6 + 0.16, over)) * smoothstep(-10.0, -7.5, map.y);
    color *= 1.0 - 0.46 * wet * soaks;
    roughness = mix(roughness, max(roughness * 0.5, 0.18), wet * smoothstep(-0.02, 0.02, over));
    if (water_surf.w > 0.02) {
        // where a wave has just been: it shines until it has soaked in, and at the top a line of foam stays a while
        vec3 run = ShoreRun(at.xz, water_surf);
        float bank = smoothstep(-10.0, -8.5, map.y) * smoothstep(3.0, 0.0, map.y), up = at.y - map.x - run.y;
        float film = (1.0 - smoothstep(-0.03, 0.02, up)) * bank * (1.0 - run.z);
        color *= 1.0 - 0.40 * film * soaks * (1.0 - wet);
        // (not the bed under the water, whose shine nobody sees: as a mirror it traced reflections of its own, all along the shallows, user 12-24)
        roughness = mix(roughness, 0.09, film * 0.85 * smoothstep(-0.12, -0.05, at.y - map.x));
        float left = exp(-up * up / (0.0004 + 0.02 * water_surf.w * water_surf.w)) * bank * (1.0 - run.z) * smoothstep(0.03, 0.16, water_surf.w);
        color = mix(color, vec3(0.62, 0.64, 0.65), FoamLace(left * 0.46, at.xz * 1.6, noise(at.xz * 0.8), 1.0) * 0.6);
        roughness = mix(roughness, 0.6, left * 0.5);
    }
#endif
}

// The eye is under water: what stands farther off fades into its colour
vec3 WaterDeep(float down) {
    return primary_light_color.xyz * primary_light_color.a * max(0.05, ws_light.y) * water_gives.xyz / water_takes.xyz * 0.42 * exp(-water_takes.xyz * 0.8 * down);
}

vec3 UnderWater(vec3 color, vec3 way, vec3 eye) {
    if (water_lake.w <= 0.0) {
        return color;
    }
    float far = length(way), up = way.y / max(0.001, far);
    // (only as far as the water goes: up through its surface)
    far = up > 0.01 ? min(far, water_lake.w / up) : far;
    vec3 takes = water_takes.xyz * 0.8;
    return color * exp(-takes * far) + WaterDeep(water_lake.w * 0.7) * (1.0 - exp(-takes * far));
}
#endif
#endif
