// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: rain on what is lit (envobject.frag, #PBR). weather_ground (ClusterInfo): how wet the land is, how full its puddles,
// how hard it rains now, the time; weather_wind: weather_wind.glsl's. Needs noise() (object_frag150.glsl).
#ifndef WEATHER_GROUND_GLSL
#define WEATHER_GROUND_GLSL
#include "weather_wind.glsl"

float rain_hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

// The rings drops make on still water: its slope there
vec2 RainRings(vec2 at, float rain) {
    vec2 slope = vec2(0.0);
    for (int i = 0; i < 3; ++i) {
        vec2 p = at * (3.0 + 1.3 * float(i)) + float(i) * 17.3, cell = floor(p);
        float turn = weather_ground.w * 1.25 + rain_hash(cell + 5.7), t = fract(turn);
        vec2 drop = cell + mod(floor(turn), 289.0) * vec2(1.7, 3.1);
        if (rain_hash(drop + 0.5) > rain * 0.9) {
            continue;
        }
        vec2 d = p - cell - 0.32 - 0.36 * vec2(rain_hash(drop), rain_hash(drop + 9.1));
        float r = length(d), off = r - 0.32 * t;
        slope += d / max(r, 0.001) * sin(off * 55.0) * smoothstep(0.075, 0.0, abs(off)) * (1.0 - t) * (1.0 - t);
    }
    return slope;
}

// How deep a puddle stands here, 0 none .. 1. `up`: the lie of the land (its normal's y); `low`: 1 in the ground's own dents;
// `ground`: how much of it is grass, rock, fallen leaves, bare earth (the generated maps' four layers)
float Puddle(vec3 at, float up, float low, vec4 ground) {
    float level_ground = smoothstep(0.962, 0.990, up);
    if (weather_ground.y <= 0.0 || level_ground <= 0.0) {
        return 0.0;
    }
    float hollow = 0.5 + 0.5 * (0.50 * noise(at.xz * 0.17 + 3.7) + 0.32 * noise(at.xz * 0.47 - 8.1) + 0.18 * noise(at.xz * 1.7)) + 0.12 * low;
    // (trodden earth holds it; rock only in its hollows; turf and leaves let it through, but for the deepest places)
    float holds = dot(ground, vec4(0.40, 0.60, 0.30, 1.0));
    float level = mix(0.92, 0.585, weather_ground.y) + 0.24 * (1.0 - holds);
    return level_ground * smoothstep(level, level + 0.045, hollow);
}

// Who steps into it (water_near.glsl)
vec2 PuddleMoved(vec2 at);

// What the rain makes of a surface. `soaks`: 1 earth, bark, cloth .. 0 metal; `away`: from the eye
void RainOn(inout vec3 color, inout float roughness, inout float reflectance, inout float metal, inout vec3 normal, vec3 at, float soaks, float puddle, float away) {
    float wet = weather_ground.x * smoothstep(-0.35, 0.45, normal.y);
    // (water between the grains: less light comes back out, and it is of a deeper colour)
    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = mix(color, max(vec3(0.0), mix(vec3(luma), color, 1.05)) * 0.42, wet * soaks);
    roughness = mix(roughness, max(roughness * 0.46, 0.16), wet);
    if (puddle > 0.0) {
        color *= 1.0 - 0.45 * puddle;
        float still = smoothstep(0.35, 0.95, puddle);
        roughness = mix(roughness, 0.05, still);
        reflectance = mix(reflectance, 0.02, still);
        metal *= 1.0 - still;
        vec2 slope = vec2(0.0);
        if (weather_ground.z > 0.0 && away < 22.0) {
            slope = RainRings(at.xz, weather_ground.z) * (0.30 * smoothstep(22.0, 9.0, away));
        }
        float speed = length(weather_wind.xy);
        slope += speed * WindGust(at.xz, weather_wind.zw) * 0.030 * vec2(noise(at.xz * 9.0 - weather_wind.zw * 1.6), noise(at.zx * 11.0 + weather_wind.wz * 1.3)) * smoothstep(40.0, 12.0, away);
        slope += PuddleMoved(at.xz);
        normal = normalize(mix(normal, normalize(vec3(slope.x, 1.0, slope.y)), still));
    }
}

// Open water: how rough the wind makes it here (1: as it was in the light airs it was made for)
float WindOnWater(vec2 at) {
    float speed = length(weather_wind.xy);
    return speed <= 0.0 ? 1.0 : mix(0.62, 2.1, smoothstep(0.05, 1.15, speed * (0.5 + 0.9 * WindGust(at, weather_wind.zw))));
}

#endif
