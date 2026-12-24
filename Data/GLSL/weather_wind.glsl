// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the wind in what grows (envobject.vert, rt_plant.comp). `wind`: xy its way and strength on the ground (x, z;
// 1: ten metres a second), zw how far its gusts have come. WindNoise, WindGust, WindPush and WindLean have twins in Source/Weather
// (air.cpp, sway.cpp), number for number: ray tracing leans a tree by the CPU's, the picture by these.
//
// Gusts are a pattern that drifts over the land with the wind. What grows answers to the one that is over it: a tree or a bush leans as a
// whole about its foot and swings back at its own pace (WindLean), a crown's boughs heave and its leaves shiver (WindCrown), and waves run
// over the grass (WindBlade). What goes through the grass bends it too (Source/Weather/meadow.cpp).
#ifndef WEATHER_WIND_GLSL
#define WEATHER_WIND_GLSL

float WindHash(ivec2 c) {
    uint h = (uint(c.x) * 0x9E3779B1u) ^ (uint(c.y) * 0x85EBCA77u);
    h ^= h >> 15u;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12u;
    return float(h >> 8u) / 16777215.0;
}

float WindNoise(vec2 p) {
    vec2 c = floor(p), f = p - c;
    f = f * f * (3.0 - 2.0 * f);
    ivec2 i = ivec2(c);
    return mix(mix(WindHash(i), WindHash(i + ivec2(1, 0)), f.x), mix(WindHash(i + ivec2(0, 1)), WindHash(i + ivec2(1, 1)), f.x), f.y);
}

// How strong it is at a place just now, 0 a lull .. 1 a gust
float WindGust(vec2 at, vec2 gone) {
    vec2 p = at - gone;
    return smoothstep(0.24, 0.78, 0.56 * WindNoise(p / 80.0) + 0.44 * WindNoise(p / 30.0 + 31.7));
}

float WindPush(float speed, float gust) {
    return speed * (0.35 + 1.30 * gust * gust);
}

// How far a whole plant leans, sideways for each metre above its foot. A small one bends more and swings faster than a tall one; farther
// than 160 m none does
vec2 WindLean(vec3 foot, float height, vec4 wind, float time, float away) {
    float speed = length(wind.xy);
    if (speed < 0.001 || away > 160.0) {
        return vec2(0.0);
    }
    vec2 way = wind.xy / speed;
    float push = WindPush(speed, WindGust(foot.xz, wind.zw));
    float pace = 44.0 / (height + 4.0), own = WindNoise(foot.xz * 0.37) * 18.85;
    float along = 1.0 + 0.50 * sin(pace * time + own) + 0.30 * sin(pace * 1.73 * time + own * 1.9);
    float across = 0.42 * sin(pace * 0.87 * time + own * 1.3);
    // (a tall tree is a thick one: stiffer still)
    float give = mix(0.150, 0.026, smoothstep(1.0, 10.0, height)) * pow(10.0 / max(height, 10.0), 0.75);
    return (way * along + vec2(-way.y, way.x) * across) * (give * push / (1.0 + 0.35 * push) * (1.0 - smoothstep(110.0, 160.0, away)));
}

// ... and its leaves, on top of that. `up`: above its foot, metres; `away`: from the eye (farther than some 25 m the ray tracing has them
// standing still, and their own shadows would flicker over them)
vec3 WindCrown(vec3 at, float up, vec4 wind, float time, float away) {
    float speed = length(wind.xy);
    if (speed < 0.001) {
        return vec3(0.0);
    }
    vec2 way = wind.xy / speed;
    float push = WindPush(speed, WindGust(at.xz, wind.zw));
    push = push / (1.0 + 0.30 * push) * clamp(up / 0.7, 0.0, 1.0) * mix(1.0, 0.35, smoothstep(17.0, 25.0, away));
    // boughs, some two metres of a crown together: they heave more than they swing
    float bough = 6.28 * (WindNoise(at.xz * 0.45) + WindNoise(vec2(at.y * 0.50, (at.x - at.z) * 0.22) + 7.3));
    float swing = 0.6 * sin(time * 2.9 + bough) + 0.4 * sin(time * 5.1 + bough * 1.7);
    float heave = 0.7 * sin(time * 3.4 + bough * 1.2) + 0.3 * sin(time * 6.3 + bough * 2.1);
    vec3 move = vec3(way.x, 0.0, way.y) * (0.03 + 0.10 * swing) + vec3(-way.y, 0.0, way.x) * (0.05 * sin(time * 2.3 + bough * 0.8));
    move.y += 0.10 * heave;
    // leaves: a shiver that comes and goes over the crown
    float leaf = at.x * 5.0 + at.y * 6.0 + at.z * 4.0, shiver = 0.45 + 0.55 * sin(time * 1.7 + bough * 1.5);
    vec3 flutter = vec3(sin(time * 9.0 + leaf), 0.8 * sin(time * 11.3 + leaf * 1.3), cos(time * 10.1 + leaf * 0.9));
    return (move + flutter * (0.012 + 0.030 * shiver * shiver)) * push;
}

// How a blade of grass at `foot` is bent by it: which way, and how far its end is turned from upright (radians). `tip` 0 at its foot .. 1 at
// its end: it is laid over by each wave that comes, springs back, and its end is late
vec2 WindBlade(vec3 foot, float tip, vec4 wind, float time) {
    float speed = length(wind.xy);
    if (speed < 0.001) {
        return vec2(0.0);
    }
    vec2 way = wind.xy / speed, p = foot.xz - wind.zw;
    float gust = WindGust(foot.xz, wind.zw);
    float wave = smoothstep(0.25, 0.80, 0.65 * WindNoise(p * 0.21 + 5.1) + 0.35 * WindNoise(p * 0.55 + 11.9));
    float push = speed * (0.30 + 0.55 * gust * gust + (0.35 + 1.15 * gust) * wave);
    float own = WindHash(ivec2(floor(foot.xz * 9.0))), late = tip * 0.9;
    float spring = 0.65 * sin(time * (7.0 + 2.5 * own) + own * 6.28 + dot(foot.xz, vec2(0.9, 0.7)) - late) + 0.35 * sin(time * (12.0 + 3.0 * own) + own * 17.0 - late * 1.6);
    float lean = push * (0.80 + 0.30 * spring * (0.4 + 0.6 * wave)) * (0.75 + 0.5 * own);
    float aside = 0.22 * push / (1.0 + push) * sin(time * (5.2 + 2.0 * own) + own * 9.0 - late);
    return way * (1.12 * (1.0 - exp(-lean * 1.15))) + vec2(-way.y, way.x) * aside;
}

// The two that bend it: what pushes it over holds it against the wind
vec2 BladeBoth(vec2 pushed, vec2 wind) {
    vec2 both = pushed + wind * (1.0 - 0.85 * smoothstep(0.25, 1.2, length(pushed)));
    float far = length(both);
    return far > 1.5 ? both * (1.5 / far) : both;
}

// Where a point of it goes, `up` metres above its foot: a blade keeps its length, so it bows, its end most of all; one that is trodden down
// lies from its foot on
vec3 BladeBend(vec2 bend, float up, float tip) {
    float far = length(bend);
    if (far < 0.0005 || up <= 0.0) {
        return vec3(0.0);
    }
    vec2 way = bend / far;
    float foot = far * mix(0.35, 0.93, smoothstep(0.85, 1.5, far)), more = far - foot, end = foot + more * tip, l = up / max(tip, 0.001);
    float middle = 0.5 * (foot + end), half_turn = 0.5 * more * tip, chord = half_turn < 0.01 ? 1.0 : sin(half_turn) / half_turn;
    return vec3(way.x * sin(middle) * chord, cos(middle) * chord - 1.0, way.y * sin(middle) * chord) * (tip * l);
}

#endif
