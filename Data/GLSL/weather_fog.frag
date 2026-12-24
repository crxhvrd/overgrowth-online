#version 150
#extension GL_ARB_shading_language_420pack : enable
// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the fog as a volume (Source/Weather/fogbank.cpp): cells from the eye out to a kilometre, laid side by side in one picture
// (weather_air.glsl, fog_reach). Two passes:
//   LIGHT: how thick the fog is in a cell, and how much of the sun gets there: a ray to it (RT_REFLECTIONS), else the shadow maps; and the
//          clouds' shadow. A few frames gathered, each at another place in the cell
//   SUM:   from the eye to the far end of each cell: the fog's light, how much of what is behind it is still seen
#include "weather_air.glsl"
#include "night_air.glsl"

#pragma bind_out_color
out vec4 out_color;

uniform vec3 eye;
uniform vec3 view_right;  // (as long as the picture is wide and high a metre ahead)
uniform vec3 view_up;
uniform vec3 view_forward;
uniform vec4 weather_fog;
uniform vec3 ws_light;

vec3 cell_way(vec2 uv) {
    uv = uv * 2.0 - 1.0;
    return normalize(view_forward + view_right * uv.x + view_up * uv.y);
}

#if defined(LIGHT)
#define RT_RAYS_ONLY
uniform float time;
#include "rt_reflect.glsl"

uniform sampler2D tex0;  // the frame before's
uniform vec4 weather_wind;
uniform vec3 eye_before;
uniform vec3 before_right;
uniform vec3 before_up;
uniform vec3 before_forward;
uniform int turn;
uniform int go_on;       // there is a frame before
uniform sampler2D tex26; // the clouds' shadow (LiveSky::Shadows)
uniform vec4 cloud_shade;
uniform vec4 cloud_shade_at;
uniform float cloud_mean;
#if !defined(RT_REFLECTIONS)
uniform sampler2DShadow tex4;
uniform mat4 shadow_matrix[4];
uniform int maps;        // 0 none, 1 one for all, 4
#endif

float bank_noise(vec3 at) {
    float level = floor(at.y), f = at.y - level;
    vec2 apart = vec2(37.31, 17.77);
    return mix(air_noise(at.xz + apart * level), air_noise(at.xz + apart * (level + 1.0)), f * f * (3.0 - 2.0 * f));
}

// (of weather_fog.x) thinner upward, in banks that drift and slowly turn over
float thick(vec3 at) {
    vec3 p = vec3(at.x - weather_wind.z * 0.4, at.y + time * 0.12, at.z - weather_wind.w * 0.4);
    float n = bank_noise(p / vec3(62.0, 13.0, 62.0)) * 0.62 + bank_noise(p / vec3(19.0, 5.0, 19.0) + 7.3) * 0.38;
    return exp(-max((at.y - weather_fog.y) * weather_fog.z, -0.8)) * mix(0.22, 1.78, smoothstep(0.24, 0.76, n)) +
           kVeil * exp(-max((at.y - weather_fog.y) * kVeilThins, -0.8));
}

float sun_gets_to(vec3 at, vec3 sun) {
    float left = 1.0;
    if (cloud_shade.w > 0.0) {
        vec2 on = at.xz - cloud_shade_at.xy * at.y, off = abs(on - cloud_shade.xy - cloud_shade_at.zw) * cloud_shade.z;
        float open = mix(textureLod(tex26, (on - cloud_shade.xy) * cloud_shade.z, 0.0).r, cloud_mean, smoothstep(0.36, 0.47, max(off.x, off.y)));
        left = 1.0 - (1.0 - open) * cloud_shade.w;
    }
#if defined(RT_REFLECTIONS)
    if (RtBlocked(at, sun, 600.0)) {
        left = 0.0;
    }
#else
    for (int i = 0; i < maps; ++i) {
        vec3 m = (shadow_matrix[maps == 1 ? 3 : i] * vec4(at, 1.0)).xyz;
        if (all(greaterThan(m, vec3(0.02))) && all(lessThan(m, vec3(0.98)))) {
            if (maps > 1) {
                m.xy = m.xy * 0.5 + vec2(float(i & 1), float(i >> 1)) * 0.5;
            }
            left *= textureLod(tex4, vec3(m.xy, m.z + 0.0002), 0.0);
            break;
        }
    }
#endif
    return left;
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy), cell = p % kFogCells.xy, tile = p / kFogCells.xy;
    int slice = tile.y * kFogTiles.x + tile.x;
    // (another place in the cell each frame)
    vec3 r = fract(vec3(air_hash(p), air_hash(p + 911), air_hash(p + 2377)) + float(turn) * vec3(0.8191725, 0.6710436, 0.5497005));
    vec3 at = eye + cell_way((vec2(cell) + r.xy) / vec2(kFogCells.xy)) * fog_reach((float(slice) + r.z) / float(kFogCells.z));

    vec2 old = vec2(0.0);
    bool known = false;
    if (go_on != 0) {
        vec3 was = eye + cell_way((vec2(cell) + 0.5) / vec2(kFogCells.xy)) * fog_reach((float(slice) + 0.5) / float(kFogCells.z)) - eye_before;
        float ahead = dot(was, before_forward);
        if (ahead > 0.0) {
            vec2 uv = vec2(dot(was, before_right) / dot(before_right, before_right), dot(was, before_up) / dot(before_up, before_up)) / ahead * 0.5 + 0.5;
            float s = fog_slice(length(was));
            known = all(greaterThanEqual(uv, vec2(0.0))) && all(lessThanEqual(uv, vec2(1.0))) && s < 1.0;
            if (known) {
                old = fog_look(tex0, uv, s * float(kFogCells.z) - 0.5).xy;
            }
        }
    }
    vec2 now = vec2(thick(at), old.y);
    // (every other cell a frame; none where there is no fog to speak of)
    if (now.x * weather_fog.x < 0.000004) {
        now.y = known ? old.y : 1.0;
    } else if (!known || ((cell.x + cell.y + slice + turn) & 1) == 0) {
        now.y = sun_gets_to(at, normalize(ws_light));
    }
    out_color = vec4(known ? mix(old, now, vec2(0.08, 0.09)) : now, 0.0, 1.0);
}
#endif

#if defined(SUM)
uniform sampler2D tex0;    // LIGHT's
uniform samplerCube tex2;  // the sky's light (sharp to dull)
uniform vec4 weather_bow;
uniform vec4 weather_flash;

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy), cell = p % kFogCells.xy, tile = p / kFogCells.xy;
    int last = tile.y * kFogTiles.x + tile.x;
    vec3 way = cell_way((vec2(cell) + 0.5) / vec2(kFogCells.xy));
    vec2 low = vec2(0.5), high = vec2(kFogCells.xy) - 0.5, size = 1.0 / vec2(kFogCells.xy * kFogTiles);
    float through = 1.0, all_light = 0.0, sunlit = 0.0, from = 0.0;
    for (int i = 0; i <= last; ++i) {
        float to = fog_reach(float(i + 1) / float(kFogCells.z));
        // (with the cells beside it: few rays each, no blotches)
        vec2 corner = vec2(ivec2(i % kFogTiles.x, i / kFogTiles.x) * kFogCells.xy), here = vec2(0.0);
        for (int j = 0; j < 4; ++j) {
            here += textureLod(tex0, (corner + clamp(vec2(cell) + 0.5 + vec2(float(j & 1), float(j >> 1)) * 1.5 - 0.75, low, high)) * size, 0.0).xy * 0.25;
        }
        float left = exp(-here.x * weather_fog.x * (to - from)), gives = through * (1.0 - left);
        all_light += gives;
        sunlit += gives * here.y;
        through *= left;
        from = to;
    }
    vec3 above = textureLod(tex2, vec3(0.0, 1.0, 0.0), 5.0).xyz;
    float night = 1.0 - smoothstep(0.006, 0.020, dot(above, vec3(0.2126, 0.7152, 0.0722)));
    vec3 sky = NightAir(above * 0.7 + 0.3 * textureLod(tex2, normalize(vec3(way.x, 0.25, way.z)), 4.0).xyz, 0.0, night);
    vec3 sun = weather_bow.rgb * weather_fog.w;
    float toward = dot(way, normalize(ws_light));
    // (what bounces about in it is nearly the same in a shadow)
    out_color = vec4(fog_light(sky, vec3(0.0), toward, weather_flash.w) * all_light + sun * 0.012 * all_light +
                     (fog_light(vec3(0.0), sun, toward, 0.0) - sun * 0.012) * sunlit, through);
}
#endif
