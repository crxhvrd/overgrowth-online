// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: snow on what is lit (envobject.frag, #PBR). ClusterInfo's snow_now: how deep it lies at the most (metres), how much of
// the land it covers, how hard it snows; snow_map: where the map about the camera is (Source/Weather/snow.h), 1 / its size, how far it
// goes. The map: how far it is trodden down (below 0: pushed up), the land's height, how much of the snow comes down there, the height of
// what stands highest. Needs noise() (object_frag150.glsl).
#ifndef WEATHER_SNOW_GLSL
#define WEATHER_SNOW_GLSL
#include "weather_snow_map.glsl"

uniform sampler2D tex32;  // the same map, coarse, 256 metres across (SnowGround::kFarPlace)

const vec3 kSnow = vec3(0.32, 0.345, 0.38);  // (real snow is twice that: in the sun it was a flat white, burned out)
const float kSnowFlat = 0.10;  // what is left of it, trodden (snow.cpp)

// How much of the map one has here, 0 far off .. 1
float SnowNear(vec2 at) {
    vec2 off = abs(at - snow_map.xy);
    return snow_map.w <= 0.0 ? 0.0 : smoothstep(snow_map.w, snow_map.w - 2.5, max(off.x, off.y));
}

// How far it is trodden down
float SnowTrodden(vec2 at) {
    return clamp(textureLod(tex31, at * snow_map.z, 0.0).x * 1.6, 0.0, 1.0) * SnowNear(at);
}

float SnowThick(vec4 m) {
    return m.z * snow_now.x * (1.0 - m.x * (1.0 - kSnowFlat));
}

// How much of a thing that looks up by `up` is white
float SnowLies(vec3 at, float up, float patches) {
    float edge = mix(1.02, 0.42, snow_now.y);
    return smoothstep(edge - 0.10, edge + 0.12, up + 0.20 * patches);
}

float SnowPatches(vec3 at) {
    return 0.6 * noise(at.xz * 0.9 + at.y * 0.7) + 0.4 * noise(at.xz * 3.7 - at.y * 2.1);
}

// How much of the coarse map one has here
float SnowFar(vec2 at) {
    vec2 off = abs(at - snow_map.xy);
    return snow_map.w <= 0.0 ? 0.0 : smoothstep(122.0, 95.0, max(off.x, off.y));
}

// Nothing falls under a roof or an overhang
float SnowOpen(vec3 at) {
    // (from the coarse map near by too: it mustn't change as one comes near)
    vec4 m = textureLod(tex32, at.xz / 256.0, 0.0);
    // (under something it goes by how far in it is, as the land's own; else only what is low is under the trees. The height over it alone
    // cut a boulder in two)
    float gets = smoothstep(0.02, 0.45, m.z), under = smoothstep(0.8, 2.4, m.w - at.y);
    return mix(1.0, mix(max(gets, smoothstep(0.2, 0.5, at.y - m.y)), gets, under), SnowFar(at.xz));
}

// The land under it: `land` its normal without the ground's own bumps, `low` 1 in those bumps' dents. Gives how white it is and how much
// light its hollows lose; `normal` becomes the snow's
float SnowOnLand(vec3 at, vec3 land, float low, float away, inout vec3 normal, out float hollow, out float trodden) {
    hollow = 0.0;
    trodden = 0.0;
    float near = SnowNear(at.xz), patches = SnowPatches(at);
    float gets = mix(1.0, textureLod(tex32, at.xz / 256.0, 0.0).z, SnowFar(at.xz));
    vec2 slope = vec2(0.0);
    if (near > 0.0) {
        const float e = 0.03;
        vec4 m = SnowMap(at.xz, snow_map.z);
        float a = SnowThick(SnowMap(at.xz + vec2(e, 0.0), snow_map.z)), b = SnowThick(SnowMap(at.xz - vec2(e, 0.0), snow_map.z));
        float c = SnowThick(SnowMap(at.xz + vec2(0.0, e), snow_map.z)), d = SnowThick(SnowMap(at.xz - vec2(0.0, e), snow_map.z));
        slope = vec2(a - b, c - d) / (2.0 * e) * near;
        slope *= min(1.0, 1.3 / max(length(slope), 0.001));
        // (lower than what lies around it: the sky is partly shut out)
        float t = SnowThick(m), around = 0.0;
        for (int i = 0; i < 4; ++i) {
            vec2 way = vec2(i < 2 ? 1.0 : -1.0, (i & 1) == 0 ? 1.0 : -1.0) * 0.11;
            around += 0.25 * SnowThick(textureLod(tex31, (at.xz + way) * snow_map.z, 0.0));
        }
        hollow = clamp((around - t) * 7.0, 0.0, 0.6) * near;
        trodden = clamp(m.x, 0.0, 1.0) * near;
        gets = mix(gets, m.z, near);
    }
    // (blown into low waves, and grains)
    float close = smoothstep(26.0, 6.0, away);
    slope += 0.13 * vec2(noise(at.xz * 0.55 + 7.0), noise(at.xz * 0.55 - 13.0)) + 0.07 * vec2(noise(at.xz * 1.9 + 3.0), noise(at.xz * 1.9 - 5.0));
    slope += (0.05 + 0.05 * trodden) * close * vec2(noise(at.xz * 14.0), noise(at.zx * 14.0 + 5.0));
    float amount = snow_now.y * smoothstep(0.0, 0.5, gets + 0.10 * patches * smoothstep(0.9, 0.5, gets)) * (1.0 - 0.25 * trodden * smoothstep(0.35, 1.0, low));
    float white = smoothstep(0.10, 0.34, amount * 1.25 - 0.45 + 0.30 * patches * (1.0 - snow_now.y) + 0.30 * low * (1.0 - amount));
    white *= smoothstep(0.48, 0.68, land.y + 0.10 * patches);
    vec3 up = normalize(normalize(land) - vec3(slope.x, 0.0, slope.y));
    normal = normalize(mix(normal, up, white * mix(0.75, 1.0, snow_now.y)));
    return white;
}

vec3 SnowColor(vec3 at, float trodden) {
    return kSnow * (1.0 + 0.05 * noise(at.xz * 2.3)) * mix(vec3(1.0), vec3(0.80, 0.83, 0.88), trodden);
}

#endif
