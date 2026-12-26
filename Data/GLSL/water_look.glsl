// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: what one sees of the water on our own maps (envobject.frag, #WATER #NATURAL)
#ifndef WATER_LOOK_GLSL
#define WATER_LOOK_GLSL
#include "water_surface.glsl"
#include "water_foam.glsl"
#include "screen_mirror.glsl"

#include "water_ice_snow.glsl"
#include "light_through.glsl"
uniform float water_ice_since;  // metres of ice come or gone since its map was made (four times a second)
uniform vec4 water_ice;        // how cold it is, how many holes there are in the ice, how much snow lies, how much falls
uniform vec4 water_holes[16];  // where, how wide, how open still

struct WaterHere {
    vec2 slope;
    float rough;   // the mean square of the slopes too fine to be seen one by one
    float curve;   // how much the waves curve (they gather the light on the bed)
    float foam;
    float ice;     // how much of it one sees, 0 .. 1
    float thick;   // metres of it
    float shore;
    float wash;    // it runs up the bank there: its rim is foam
    vec2 flow;     // metres a second
};

const float kWaterCarry = 2.6;  // (seconds: how long a pattern goes with a current before it begins anew)

float WaterNoise(vec2 at) { return 0.6 * noise(at) + 0.3 * noise(at * 2.7 + 7.3) + 0.1 * noise(at * 7.1 - 3.1); }

WaterHere WaterLook(vec2 at, float away) {
    WaterHere w;
    vec4 near_by = WaterMoved(at);
    w.slope = near_by.yz;
    w.foam = near_by.w;
    w.rough = 0.0;
    w.curve = 0.0;
    w.ice = w.thick = 0.0;
    w.shore = 100.0;
    w.wash = 0.0;
    w.flow = vec2(0.0);
    if (water_map.z <= 0.0) {
        return w;
    }
    vec4 map = WaterMap(at), now = WaterNow(at);
    w.shore = map.y;
    w.flow = map.zw;
    vec3 much = now.xyz * WaterRoom(map.y);
    // squalls run over it: dark patches of short waves
    float gust = WindGust(at, weather_wind.zw);
    much.z *= 0.55 + 0.9 * gust;
    much.y *= 0.88 + 0.24 * gust;

    if (water_ice.x > 0.0) {
        float edge = 0.020 * (WaterNoise(at * 0.9) + 0.35 * noise(at * 5.0));
        w.thick = max(0.0, now.w + (now.w > 0.0 ? water_ice_since : 0.0) + edge - 0.004);
        for (int i = 0; i < int(water_ice.y); ++i) {
            float off = distance(at, water_holes[i].xy) - water_holes[i].z * (1.0 + 0.22 * noise(at * 3.1) + 0.10 * noise(at * 9.0));
            w.thick = mix(w.thick, min(w.thick, max(0.0, off * 0.8)), smoothstep(0.0, 0.3, water_holes[i].w));
        }
        w.ice = smoothstep(0.018, 0.034, w.thick);
        much *= 1.0 - smoothstep(0.004, 0.02, w.thick);
        w.slope *= 1.0 - w.ice;
        w.foam *= 1.0 - w.ice;
    }

    vec2 a = at * water_tiles.x, b = kWaterTurn * a, c = at * water_tiles.y + 0.004 * near_by.yz;
    vec4 middle_a = texture(tex36, a), middle_b = texture(tex36, b), small = texture(tex37, c);
    float runs = length(w.flow) * (1.0 - w.ice);
    if (runs > 0.05) {
        // a current: its pattern goes with it, for a while and begun anew, two of them in turn
        float turn = weather_ground.w / kWaterCarry, p = fract(turn), q = fract(turn + 0.5), other = abs(p * 2.0 - 1.0);
        vec2 at_p = at - w.flow * (kWaterCarry * p) + vec2(3.7, 1.9) * floor(turn), at_q = at - w.flow * (kWaterCarry * q) + vec2(2.3, 5.1) * floor(turn + 0.5);
        float strong = smoothstep(0.05, 0.9, runs);
        small = mix(small, mix(texture(tex37, at_p * water_tiles.y), texture(tex37, at_q * water_tiles.y), other), strong);
        // wrinkles, wider ones, and smooth places where it wells up
        vec4 wide = mix(texture(tex37, at_p * water_tiles.y * 0.31), texture(tex37, at_q * water_tiles.y * 0.31), other);
        float wells = mix(WaterNoise(at_p * 0.42), WaterNoise(at_q * 0.42), other);
        much.z = max(much.z, 0.75 * strong) * mix(1.0, 0.35, strong * smoothstep(0.05, 0.45, wells));
        w.slope += (wide.yz * 0.55 + small.yz * 0.4) * strong * (1.0 - 0.6 * smoothstep(0.05, 0.45, wells));
        vec2 way = w.flow / runs;
        w.slope += way * (0.05 * strong * mix(noise(at_p * 0.9), noise(at_q * 0.9), other));
        // foam that drifts on it in long threads
        vec2 along_p = vec2(dot(at_p, way) * 0.16, dot(at_p, vec2(-way.y, way.x)) * 1.05), along_q = vec2(dot(at_q, way) * 0.16, dot(at_q, vec2(-way.y, way.x)) * 1.05);
        w.foam += smoothstep(0.34, 0.85, mix(noise(along_p), noise(along_q), other) + 0.3 * noise(at * 0.11)) * 0.42 * smoothstep(0.35, 1.2, runs);
    }
    vec2 turned = vec2(dot(kWaterTurn[0], middle_b.yz), dot(kWaterTurn[1], middle_b.yz));
    w.slope += (middle_a.yz * 0.8 + turned * 0.6) * much.y + small.yz * much.z;
    w.curve = (middle_a.w * 0.8 + middle_b.w * 0.23) * much.y + small.w * much.z * 0.5;
    // (their smaller copies have lost the finest: as roughness it is still there)
    float lost_a = clamp(log2(max(1.0, length(fwidth(a)) * 128.0)) / 5.0, 0.0, 1.0), lost_c = clamp(log2(max(1.0, length(fwidth(c)) * 128.0)) / 5.0, 0.0, 1.0);
    w.rough = water_steep.x * much.y * much.y * 0.8 * lost_a + water_steep.y * much.z * much.z * lost_c;
    if (water_tiles.w > 0.0) {
        vec4 big = texture(tex38, at * water_tiles.z);
        w.slope += big.yz * much.x;
        w.curve += big.w * much.x;
        // crests that break
        float wind = water_steep.w;
        w.foam += smoothstep(6.0, 14.0, wind) * smoothstep(0.35, 1.1, -(big.w * much.x * 3.0 + middle_a.w * much.y) + 0.35 * noise(at * 0.7)) * 0.7;
    } else {
        w.foam += smoothstep(8.5, 16.0, water_steep.w) * smoothstep(0.9, 2.2, -middle_a.w * much.y) * smoothstep(6.0, 30.0, map.y) * 0.45;
    }
    // waves that come in to the bank, break and run up it
    if (water_comes.x > 0.0 && map.y < 64.0 * water_comes.y) {
        vec2 off;
        vec4 surf = WaterComes(now);
        float bank = WaterBank(at, map.y, off), e = max(0.10 * surf.y, 0.6 * length(fwidth(at)));
        vec2 here = ShoreWave(at, bank, surf), there = ShoreWave(at, bank + e, surf);
        w.slope += off * clamp((there.x - here.x) / e, -1.6, 1.6) * step(0.0, bank);
        w.foam = max(w.foam, here.y);
        vec3 run = ShoreRun(at, surf);
        w.wash = smoothstep(0.03, 0.16, surf.w) * smoothstep(5.0 * surf.y, 0.5, bank) * (1.0 - 0.75 * run.z);
    }
    return w;
}

// The part of the light that goes back from its surface, seen at `c` (the angle's cosine), with waves of that roughness on it
float WaterSheen(float c, float rough) {
    float sigma = sqrt(rough);
    return clamp(0.02 + 0.98 * pow(1.0 - c, 5.0 * exp(-2.69 * sigma)) / (1.0 + 22.7 * pow(sigma, 1.5)), 0.0, 1.0);
}

// The sun on it: all the slopes that send it to the eye (its own disc makes the smoothest water's glint half a degree wide)
float WaterGlint(vec3 sun, vec3 view, vec2 slope, float rough) {
    vec3 h = sun + view;
    if (sun.y <= 0.0 || h.y <= 0.0) {
        return 0.0;
    }
    vec2 off = -h.xz / h.y - slope;
    float r = 2.0 * rough + 0.0011, up = normalize(h).y;
    return min(90.0, exp(-dot(off, off) / r) / (3.14159 * r) / (4.0 * max(0.06, view.y) * up * up * up * up));
}

// Where a look goes on from it. (Of waves too far to be told apart one sees those that lean toward the eye: they show a higher piece of the sky)
vec3 WaterAway(vec3 way, float rough) {
    float lean = 0.75 * sqrt(rough);
    return normalize(vec3(way.x, max(0.015, abs(way.y)) + lean * exp(-abs(way.y) / max(0.01, 1.5 * lean)), way.z));
}

// Foam: bubbles that thin out into a net. `pattern`: the froth's picture
float WaterFoam(float much, float pattern, vec2 at, WaterHere w) {
    float fine = smoothstep(0.42, 0.10, length(fwidth(at))), bent = noise(at * 0.8) + pattern;
    much *= 0.86 + 0.3 * noise(at * 0.55);
    if (length(w.flow) < 0.05 || fine <= 0.0) {
        return FoamLace(much, at, bent, fine);
    }
    float turn = weather_ground.w / kWaterCarry, p = fract(turn), q = fract(turn + 0.5);
    return mix(FoamLace(much, at - w.flow * (kWaterCarry * p) + vec2(3.7, 1.9) * floor(turn), bent, fine),
               FoamLace(much, at - w.flow * (kWaterCarry * q) + vec2(2.3, 5.1) * floor(turn + 0.5), bent, fine), abs(p * 2.0 - 1.0));
}

// Ice over what is under it, lit. Clear and dark where it is new; whiter with its bubbles and cracks, and with the snow on it
// `look`: from the eye to it; `sun`: toward the sun, `lit` of which reaches it
vec3 WaterIce(vec3 under, vec2 at, WaterHere w, vec3 light, vec3 look, vec3 sun, float lit) {
    // (bent as it goes in: steeper down than the look. What is in the ice lies deeper than its face, and moves against it)
    float down = sqrt(1.0 - (1.0 - look.y * look.y) / 1.72), sun_down = sqrt(1.0 - (1.0 - sun.y * sun.y) / 1.72);
    vec2 in_it = at + look.xz / 1.31 / down * min(w.thick, 0.5) * 0.45;
    float white = clamp(w.thick * 3.0, 0.0, 0.62) * (0.45 + 0.75 * WaterNoise(in_it * 0.55));
    vec2 bent = in_it + 0.8 * vec2(noise(in_it * 0.7), noise(in_it * 0.7 + 9.0));
    float cracks = smoothstep(0.035, 0.0, abs(noise(bent * 0.33))) * 0.55 + smoothstep(0.03, 0.0, abs(noise(bent * 0.9 + 4.0))) * 0.30 + smoothstep(0.03, 0.0, abs(noise(at * 3.0))) * 0.10;
    // (what is under it is seen through all of it, lit through all of it; the bubbles in it through half. A crack is white, and catches the sun)
    float way = 1.0 / down + 1.0 / max(0.35, sun_down);
    cracks *= smoothstep(0.02, 0.09, w.thick);
    float on = max(0.0, dot(look, sun));
    vec3 from_it = light * vec3(0.25, 0.275, 0.285) * IceLeaves(0.5 * w.thick * way);
    vec3 from_crack = light * 0.29 * IceLeaves(0.2 * w.thick * way) + GetDirectColor(lit) * primary_light_color.a * (0.11 * on * on * on * on);
    vec3 ice = under * 0.94 * IceLeaves(w.thick * way);
    ice = mix(ice, from_it, clamp(white, 0.0, 0.92));
    ice = mix(ice, from_crack, min(cracks, 0.92));
    // (as deep as the layer of it is there, snow.cpp's kDeepest and what it gives ice: where that has ended the ice is bare)
    float snow = IceSnowWhite(0.17 * 0.55 * water_ice.z * smoothstep(0.03, 0.12, w.thick) - IceSnowThins(at));
    return mix(ice, light * vec3(0.32, 0.345, 0.38), snow);  // (weather_snow.glsl's kSnow: nearer to real snow's it was a glaring white sheet beside the land's)
}
#endif
