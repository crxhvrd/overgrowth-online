// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: rain and snow on a character (Source/Weather/onbody.h). All of it by the place on the body as the model stands
// (`rest`), so that it stays where it is while the body moves. Needs noise() and SnowColor's kSnow
#ifndef WEATHER_BODY_GLSL
#define WEATHER_BODY_GLSL

uniform vec4 body_weather;  // soaked, snow on what faces up, what it took on from the ground (all in all), how hard it rains on it now
uniform vec4 body_sand;     // the sand's colour; how much is on it, all in all
uniform vec4 body_mud;      // on the legs: sand, mud; how wet the mud is still; how much of it, all in all
uniform vec4 body_legs;     // the model's lowest place, 1 / its height, how wet the legs are, how much snow is on them

// The place on the body in about metres, feet at 0
vec3 BodyAt(vec3 rest) {
    return vec3(rest.x, rest.y - body_legs.x, rest.z) * (body_legs.y * 1.9);
}

// Noise over the body: from the front and from the side, as it faces
float BodyNoise(vec3 p, vec3 n, float often) {
    float side = smoothstep(0.35, 0.65, abs(n.x) / max(abs(n.x) + abs(n.z), 0.001));
    return mix(noise(p.xy * often), noise(p.zy * often + 7.3), side);
}

// How white it is. `n`: where it faces now; `touch`: the snow this part of it came down on, how much and on which side
float BodySnow(vec3 rest, vec3 rest_n, vec3 n, vec4 touch, float away) {
    if (body_weather.y + body_weather.z + body_legs.w <= 0.0) {
        return 0.0;
    }
    vec3 p = BodyAt(rest);
    float near_by = smoothstep(9.0, 3.0, away);  // (finer than a pixel further off)
    float broad = BodyNoise(p, rest_n, 9.0), fine = BodyNoise(p, rest_n, 46.0) * smoothstep(22.0, 9.0, away), grain = BodyNoise(p, rest_n, 210.0) * near_by;
    // (first in grains on the shoulders and the head, then a cover that reaches down the sides)
    // (bare hands and arms are warm: it melts there)
    float edge = mix(1.15, 0.46, pow(body_weather.y, 0.8)) + 0.34 * smoothstep(0.38, 0.62, abs(p.x));
    float lies = n.y + 0.16 * broad + 0.16 * fine;
    float white = smoothstep(edge - 0.16, edge + 0.34, lies + 0.34 * grain) * smoothstep(0.0, 0.10, body_weather.y);
    white *= 0.93 - 0.10 * smoothstep(0.1, 0.6, fine) - 0.12 * grain;
    float clings = 0.5 + 0.34 * broad + 0.24 * fine + 0.14 * grain;
    float one_side = length(touch.xyz), round = max(0.0, touch.w - one_side);
    float took = min(1.0, round + (one_side > 0.001 ? one_side * smoothstep(-0.30, 0.60, dot(rest_n, touch.xyz) / one_side) : 0.0));
    white = max(white, smoothstep(-0.04, 0.26, took * 1.10 - clings) * smoothstep(0.0, 0.15, took) * 0.88);
    float low = smoothstep(0.62, 0.12, p.y + 0.10 * broad);
    return max(white, smoothstep(-0.04, 0.26, body_legs.w * low * 1.25 - clings * 0.85) * 0.88);
}

// Its own light and dark: crumbs and hollows, not a coat of paint
float BodySnowShade(vec3 rest, vec3 rest_n, float away) {
    vec3 p = BodyAt(rest);
    return 0.66 + 0.12 * BodyNoise(p, rest_n, 30.0) + 0.14 * BodyNoise(p, rest_n, 120.0) * smoothstep(9.0, 3.0, away);
}

// How much of what it touched is on it there (`touch`: how much, w, and on which side)
float BodyTook(vec3 rest_n, vec4 touch) {
    float one_side = length(touch.xyz), round = max(0.0, touch.w - one_side);
    return min(1.0, round + (one_side > 0.001 ? one_side * smoothstep(-0.35, 0.60, dot(rest_n, touch.xyz) / one_side) : 0.0));
}

// Sand and mud on it. Sand is grains: thick where much is, single ones about it. Mud is smears with a clean edge and spots thrown up the
// legs, dark and shining while it is wet, pale and dull when it has dried. How much of it is covered
float GrimeBody(inout vec3 color, inout float roughness, inout float reflectance, inout float metal, vec3 rest, vec3 rest_n, vec4 sanded, vec4 muddied, float away) {
    vec3 p = BodyAt(rest);
    float near_by = smoothstep(9.0, 3.0, away), broad = BodyNoise(p, rest_n, 8.0), fine = BodyNoise(p, rest_n, 37.0) * smoothstep(22.0, 9.0, away);
    float grain = BodyNoise(p, rest_n, 260.0) * near_by, crumb = BodyNoise(p, rest_n, 120.0) * smoothstep(12.0, 5.0, away);
    float mud = 0.0, sand = 0.0;
    if (body_mud.w > 0.0) {
        float took = BodyTook(rest_n, muddied);
        mud = smoothstep(0.0, 0.12, took * 1.15 - (0.42 + 0.34 * broad + 0.22 * fine + 0.07 * crumb)) * smoothstep(0.0, 0.10, took);
        // (spots: fewer the higher)
        float low = body_mud.y * smoothstep(0.95, 0.05, p.y + 0.10 * broad);
        mud = max(mud, smoothstep(0.0, 0.10, low * 1.10 - (0.52 + 0.30 * fine + 0.38 * BodyNoise(p, rest_n, 64.0) + 0.10 * broad)) * smoothstep(0.0, 0.08, low));
        float wet = body_mud.z;
        vec3 earth = mix(vec3(0.160, 0.120, 0.070), vec3(0.078, 0.053, 0.032), wet) * (1.0 + 0.22 * fine + 0.12 * crumb);
        color = mix(color, earth, mud * 0.94);
        roughness = mix(roughness, mix(0.86, 0.34, wet), mud);
        reflectance = mix(reflectance, mix(0.028, 0.036, wet), mud);
    }
    if (body_sand.w > 0.0) {
        float took = max(BodyTook(rest_n, sanded), body_mud.x * smoothstep(0.80, 0.05, p.y + 0.12 * broad));
        // (a film of the finest of it wherever it touched, crusts and grains upon that)
        float film = smoothstep(0.02, 0.55, took) * clamp(0.46 + 0.16 * broad + 0.12 * fine, 0.0, 1.0);
        float cover = took * 1.30 - (0.50 + 0.24 * broad + 0.16 * fine);
        // (from afar its share of the place, close by each grain there or not)
        sand = mix(smoothstep(-0.30, 0.34, cover), smoothstep(0.0, 0.22, cover + 0.34 * grain + 0.24 * crumb), near_by) * smoothstep(0.0, 0.10, took);
        sand = max(sand * 0.92, film);
        color = mix(color, body_sand.xyz * (0.94 + 0.20 * grain + 0.12 * crumb), sand);
        roughness = mix(roughness, 0.88, sand);
        reflectance = mix(reflectance, 0.026, sand);
    }
    float all = max(mud, sand);
    metal *= 1.0 - all;
    return all;
}

// How wet it is. `washed`: from the water it was in, by bone
float BodyWet(vec3 rest, vec3 rest_n, float washed) {
    if (body_weather.x + body_legs.z + washed <= 0.0) {
        return 0.0;
    }
    vec3 p = BodyAt(rest);
    if (washed > 0.0) {  // (it creeps up in the fur a little, here more, there less)
        washed = smoothstep(0.10, 0.62, washed + 0.16 * BodyNoise(p, rest_n, 11.0) + 0.08 * BodyNoise(p, rest_n, 45.0));
    }
    // (the head, the shoulders and the back of the arms first; it runs down from there)
    float high = clamp(0.40 * p.y / 1.9 + 0.60 * (0.5 + 0.5 * rest_n.y), 0.0, 1.0), broad = BodyNoise(p, rest_n, 7.0);
    float wet = smoothstep(0.0, 0.45, body_weather.x * 1.5 - 0.85 * (1.0 - high) + 0.10 * broad * (1.0 - body_weather.x));
    wet *= smoothstep(0.0, 0.12, body_weather.x);
    return max(max(wet, washed), body_legs.z * smoothstep(0.75, 0.15, p.y + 0.12 * broad));
}

// Wet fur and cloth: darker, of a deeper colour, in clumps with the skin between them; and water that runs down it.
// `across`: the way round the body here, in the world; `soaks`: 1 fur, cloth .. 0 metal; `away`: from the eye
void WetBody(inout vec3 color, inout float roughness, inout float reflectance, inout vec3 normal, vec3 rest, vec3 rest_n, vec3 across, float wet, float soaks, float away, float now) {
    vec3 p = BodyAt(rest);
    float side = smoothstep(0.35, 0.65, abs(rest_n.x) / max(abs(rest_n.x) + abs(rest_n.z), 0.001));
    vec2 at = vec2(mix(p.x, p.z, side), p.y);
    // clumps: long down the body, narrow round it
    float seen = smoothstep(9.0, 3.0, away);
    vec2 q = vec2(at.x * 150.0 + 1.6 * noise(at * 22.0), at.y * 17.0);
    float a = noise(q), b = noise(q + vec2(0.35, 0.0)), clump = 0.5 + 0.5 * a;
    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = mix(color, max(vec3(0.0), mix(vec3(luma), color, 1.18)) * mix(0.43, 0.25 + 0.22 * clump, seen), wet * soaks);
    normal = normalize(normal + across * ((a - b) * 0.8 * wet * soaks * seen));
    roughness = mix(roughness, mix(max(roughness * 0.45, 0.24), 0.18, 1.0 - soaks), wet);
    reflectance = mix(reflectance, max(reflectance, 0.036), wet);
    // drops that run: a bead with its track behind it, here and there one, more in the rain
    float runs = wet * clamp(0.35 * body_weather.x + 0.65 * body_weather.w, 0.0, 1.0) * smoothstep(7.0, 2.5, away);
    if (runs > 0.0) {
        for (int i = 0; i < 2; ++i) {
            float columns = i == 0 ? 34.0 : 61.0, x = at.x * columns + 0.5 * noise(vec2(at.y * 9.0, float(i) * 5.0)), column = floor(x);
            float own = rain_hash(vec2(column, 3.0 + side + float(i) * 11.0)), rows = i == 0 ? 2.2 : 3.7;
            float t = at.y * rows + now * (0.18 + 0.75 * own * own) + own * 17.0, row = floor(t), along = fract(t);
            if (rain_hash(vec2(column + 0.5, mod(row, 289.0))) > runs * 0.55) {
                continue;
            }
            // (`along` 0: its lower end)
            float aside = (fract(x) - 0.5) * 2.0, bead = smoothstep(1.0, 0.2, length(vec2(aside * 1.7, (along - 0.07) * 22.0 / rows * 2.2)));
            float track = smoothstep(0.55, 0.15, abs(aside)) * smoothstep(0.05, 0.10, along) * smoothstep(0.75, 0.10, along);
            float water = max(bead, 0.45 * track);
            roughness = mix(roughness, 0.07, water);
            normal = normalize(normal + across * (aside * 0.9 * water));
            color *= 1.0 - 0.18 * track;
        }
    }
}

#endif
