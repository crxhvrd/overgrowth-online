// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: fog on the low ground and the rainbow (Source/Weather/storm.h): for the land (envobject.frag, NaturalHaze) and for the
// sky behind it (weather_sky.frag)
#ifndef WEATHER_AIR_GLSL
#define WEATHER_AIR_GLSL

const vec3 kFlashTint = vec3(0.80, 0.88, 1.0);

float air_hash(ivec2 p) {
    uint h = (uint(p.x) * 0x9E3779B1u) ^ (uint(p.y) * 0x85EBCA77u);
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return float(h >> 8) / 16777215.0;
}

float air_noise(vec2 at) {
    vec2 cell = floor(at), f = at - cell;
    ivec2 c = ivec2(cell);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(air_hash(c), air_hash(c + ivec2(1, 0)), f.x), mix(air_hash(c + ivec2(0, 1)), air_hash(c + ivec2(1, 1)), f.x), f.y);
}

// Over the fog itself, hundreds of metres up: a thin veil of the same damp air. It pales the sky, most of all low down
const float kVeil = 0.17, kVeilThins = 1.0 / 320.0;

float fog_layer(float thick, float thins, float over, vec3 way, float far) {
    float high = max(over * thins, -0.8), rise = way.y * thins * far;
    rise = clamp(rise, -(high + 0.8), 60.0);  // (never thicker than a little under the low ground)
    return thick * far * exp(-high) * (abs(rise) < 0.002 ? 1.0 - 0.5 * rise : (1.0 - exp(-rise)) / rise);
}

// How much fog there is between the eye and what is `far` metres off. `fog`: Weather::Aloft's; `gone`: how far the wind has carried it
float fog_thick(vec4 fog, vec2 gone, vec3 eye, vec3 way, float far) {
    far = min(far, 7000.0);
    // (it thins upward: the whole of it along the way, in one sum)
    float all = fog_layer(fog.x, fog.z, eye.y - fog.y, way, far), veil = fog_layer(fog.x * kVeil, kVeilThins, eye.y - fog.y, way, far);
    // (in banks that drift)
    float reach = min(far, 420.0), n = 0.0;
    for (int i = 0; i < 3; ++i) {
        vec2 at = eye.xz + way.xz * reach * (0.2 + 0.38 * float(i)) - gone * 0.4;
        n += air_noise(at / 85.0) * 0.65 + air_noise(at / 27.0 + 13.7) * 0.35;
    }
    // (toward the sky there is all of them at once: evenly, no streaks up there)
    return veil + all * mix(1.0, mix(0.45, 1.55, smoothstep(0.22, 0.78, n / 3.0)), 1.0 - smoothstep(0.02, 0.22, way.y));
}

// What the fog itself shines with: the sky's light, `sun`'s mostly near it, the lightning's
vec3 fog_light(vec3 sky, vec3 sun, float toward, float flash) {
    float ring = 0.64 / (12.57 * pow(max(1.36 - 1.2 * toward, 0.05), 1.5));
    return sky + sun * (ring + 0.02) + kFlashTint * flash;
}

// The fog as a volume (weather_fog.frag, Source/Weather/fogbank.cpp): cells across, up and away, each layer of them a tile of one picture; thin
// ones near the eye, the last one ends a kilometre off
const ivec3 kFogCells = ivec3(160, 90, 64);
const ivec2 kFogTiles = ivec2(8, 8);
const float kFogFar = 1000.0;

float fog_reach(float s) {
    return 8.0 * (pow(126.0, s) - 1.0);
}

float fog_slice(float away) {
    return log(away * 0.125 + 1.0) / log(126.0);
}

// Between layers (`layer`: whole on a layer of the picture's)
vec4 fog_look(sampler2D cells, vec2 uv, float layer) {
    layer = clamp(layer, 0.0, float(kFogCells.z - 1));
    int a = int(layer), b = min(a + 1, kFogCells.z - 1);
    vec2 half_cell = 0.5 / vec2(kFogCells.xy), tiles = vec2(kFogTiles);
    uv = clamp(uv, half_cell, 1.0 - half_cell);
    return mix(textureLod(cells, (vec2(a % kFogTiles.x, a / kFogTiles.x) + uv) / tiles, 0.0),
               textureLod(cells, (vec2(b % kFogTiles.x, b / kFogTiles.x) + uv) / tiles, 0.0), layer - float(a));
}

// From the eye to `away`: its light, how much of what is there is still seen
vec4 fog_before(sampler2D volume, vec2 uv, float away) {
    float layer = fog_slice(min(away, kFogFar)) * float(kFogCells.z) - 1.0;  // (each has the sum to its far end)
    vec4 all = fog_look(volume, uv, layer);
    return layer < 0.0 ? mix(vec4(0.0, 0.0, 0.0, 1.0), all, layer + 1.0) : all;
}

// How much of the shower that has gone by is on the way to what is `far` off: kilometres away, behind the land; in curtains that keep their
// place out there, so a rainbow is stronger here and weaker there, and those parts don't come along with the eye
float gone_shower(vec3 eye, vec3 way, float far, vec2 gone) {
    vec2 at = (eye.xz + way.xz * 2600.0 - gone * 0.6) / 620.0;
    float curtains = air_noise(at) * 0.65 + air_noise(at * 2.7 + 5.1) * 0.35;
    return (1.0 - exp(-max(far - 1100.0, 0.0) * 0.0008)) * mix(0.15, 1.25, smoothstep(0.25, 0.70, curtains));
}

// Red outside, 42 degrees about the point across from the sun; the second one fainter, the other way round; a little brighter inside
vec3 rainbow(vec3 way, vec3 sun) {
    float a = degrees(acos(clamp(-dot(way, sun), -1.0, 1.0)));
    if (a > 57.0) return vec3(0.0);
    vec3 one = (vec3(a) - vec3(42.2, 41.4, 40.6)) / vec3(0.62, 0.55, 0.60), two = (vec3(a) - vec3(50.6, 51.8, 53.2)) / vec3(0.95, 0.95, 1.05);
    return exp(-one * one) + 0.26 * exp(-two * two) + 0.16 * smoothstep(42.0, 39.5, a);
}
#endif
