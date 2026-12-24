// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the shape of the water on our own maps (Source/Water), for both stages of envobject #WATER
#ifndef WATER_SURFACE_GLSL
#define WATER_SURFACE_GLSL

#include "water_shore.glsl"

uniform sampler2D tex34;  // all of it, a place a metre: its level, how far the bank is (below 0: on land), the current
uniform sampler2D tex35;  // now: how high the waves are, long, middle and short, 1 as in their pictures; how thick the ice is
uniform sampler2D tex36;  // the waves: height, slope x and z, how much it curves. Middle ...
uniform sampler2D tex37;  // ... short ...
uniform sampler2D tex38;  // ... long
uniform sampler2D tex39;  // what moves in it about the camera: height, slope x and z, foam
uniform vec4 water_map;    // where the map begins, 1 / its size, 1: there is one, the sea's level (far below everything: no sea)
uniform vec4 water_grid;   // the fine mesh: its middle, how far it goes, 1 if this is it
uniform vec4 water_tiles;  // 1 / the pictures' sizes: middle, short, long; 1: with the long ones
uniform vec4 water_steep;  // the mean squares of their slopes: middle, short, long; the wind, metres a second
uniform vec4 water_by;     // ClusterInfo's water_near
uniform vec4 water_comes;  // ClusterInfo's water_surf

const mat2 kWaterTurn = mat2(0.9397, 0.3420, -0.3420, 0.9397) * 0.618;  // (a second time over the first, so that nobody sees it repeat)

vec4 WaterMap(vec2 at) { return textureLod(tex34, (at - water_map.x) * water_map.y, 0.0); }
vec4 WaterNow(vec2 at) { return textureLod(tex35, (at - water_map.x) * water_map.y, 0.0); }

vec4 WaterMoved(vec2 at) {
    vec2 off = abs(at - water_by.yz);
    float far = max(off.x, off.y);
    return far >= water_by.w ? vec4(0.0) : textureLod(tex39, at * water_by.x, 0.0) * smoothstep(water_by.w, water_by.w - 3.0, far);
}

// How much of the long, the middle and the short waves there is so far from the bank
vec3 WaterRoom(float shore) { return vec3(smoothstep(-2.0, 60.0, shore), smoothstep(-1.0, 9.0, shore) * 0.92 + 0.08, smoothstep(-0.6, 2.0, shore)); }

// How far the bank is, without the map's steps, and which way it is not
float WaterBank(vec2 at, float shore, out vec2 away) {
    const float e = 1.8;
    vec4 s = vec4(WaterMap(at + vec2(e, 0.0)).y, WaterMap(at - vec2(e, 0.0)).y, WaterMap(at + vec2(0.0, e)).y, WaterMap(at - vec2(0.0, e)).y);
    away = vec2(s.x - s.y, s.z - s.w);
    away /= max(0.4, length(away));
    return 0.36 * shore + 0.16 * (s.x + s.y + s.z + s.w);
}

// The waves that come in there, `now`: WaterNow
vec4 WaterComes(vec4 now) {
    float much = water_tiles.w > 0.0 ? 0.6 + 0.4 * now.x : now.y;
    return water_comes * vec4(much, 1.0, 1.0, much) * (now.w > 0.004 ? vec4(0.0, 1.0, 1.0, 0.0) : vec4(1.0));
}

// Its height over the still surface
float WaterHigh(vec2 at, vec3 much) {
    float h = (textureLod(tex36, at * water_tiles.x, 0.0).x * 0.8 + textureLod(tex36, kWaterTurn * at * water_tiles.x, 0.0).x * 0.6) * much.y;
    if (water_tiles.w > 0.0) {
        h += textureLod(tex38, at * water_tiles.z, 0.0).x * much.x;
    }
    return h;
}

// The fine mesh's place, `corner` -1 .. 1
vec2 WaterPlace(vec2 corner) {
    float a = water_tiles.w > 0.0 ? 0.04 : 0.23;
    return water_grid.xy + water_grid.z * corner * (a + (1.0 - a) * corner * corner);
}
#endif
