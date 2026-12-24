// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the sand of beaches and banks (envobject.frag, #PBR #TERRAIN). ClusterInfo's sand_map: the middle of the map of what is
// pressed into it (Source/Weather/sand.h: metres, below 0 pushed up; the mesh itself goes down there, envobject.vert #SAND_SHELL), 1 / its size, how far it goes (0: this land has no sand). Needs noise(),
// water_near.glsl and weather_wind.glsl.
#ifndef WEATHER_SAND_GLSL
#define WEATHER_SAND_GLSL

uniform sampler2D tex40;

float SandDeep(vec2 at) { return textureLod(tex40, at * sand_map.z, 0.0).x; }

// The wind's ripples: how high, 0 .. 1, with a long side and a short one
float SandRipple(float p) { return 0.5 + 0.5 * sin(p + 0.55 * sin(p)); }

// The picture of the grains three times, each turned and moved another way, and which of them one sees changes every hand's breadth or two:
// the same dark specks came again in every tile of it, rows of them (user 12-24)
#define SAND_GRAINS
const mat2 kSandTurn1 = mat2(0.7986, 0.6018, -0.6018, 0.7986), kSandTurn2 = mat2(-0.4540, 0.8910, -0.8910, -0.4540);  // (37 degrees, 117)

vec3 SandWhich(vec2 at) {
    vec3 w = vec3(noise(at * 1.9), noise(at * 2.3 + 31.0), noise(at * 2.1 + 67.0)) + 0.35 * vec3(noise(at * 7.1 + 3.0), noise(at * 6.3 + 13.0), noise(at * 6.7 + 41.0));
    w = exp(9.0 * (w - max(w.x, max(w.y, w.z))));
    return w / (w.x + w.y + w.z);
}

vec4 SandGrains(sampler2DArray tex, float layer, vec2 uv, vec2 dx, vec2 dy, vec2 at) {
    vec3 w = SandWhich(at);
    vec4 sum = vec4(0.0);
    if (w.x > 0.01) { sum += w.x * textureGrad(tex, vec3(uv, layer), dx, dy); }
    if (w.y > 0.01) { sum += w.y * textureGrad(tex, vec3(kSandTurn1 * uv * 0.87 + 0.37, layer), kSandTurn1 * dx * 0.87, kSandTurn1 * dy * 0.87); }
    if (w.z > 0.01) { sum += w.z * textureGrad(tex, vec3(kSandTurn2 * uv * 1.13 + 0.71, layer), kSandTurn2 * dx * 1.13, kSandTurn2 * dy * 1.13); }
    return sum / max(0.001, dot(w, step(vec3(0.01), w)));
}

// (its normals, 0 .. 1 in x and y, turned back)
vec4 SandGrainsNormal(sampler2DArray tex, vec2 uv, vec2 dx, vec2 dy, vec2 at) {
    vec3 w = SandWhich(at);
    vec4 sum = vec4(0.0);
    if (w.x > 0.01) { sum += w.x * textureGrad(tex, vec3(uv, 3.0), dx, dy); }
    if (w.y > 0.01) {
        vec4 n = textureGrad(tex, vec3(kSandTurn1 * uv * 0.87 + 0.37, 3.0), kSandTurn1 * dx * 0.87, kSandTurn1 * dy * 0.87);
        sum += w.y * vec4((n.xy - 0.5) * kSandTurn1 + 0.5, n.zw);
    }
    if (w.z > 0.01) {
        vec4 n = textureGrad(tex, vec3(kSandTurn2 * uv * 1.13 + 0.71, 3.0), kSandTurn2 * dx * 1.13, kSandTurn2 * dy * 1.13);
        sum += w.z * vec4((n.xy - 0.5) * kSandTurn2 + 0.5, n.zw);
    }
    return sum / max(0.001, dot(w, step(vec3(0.01), w)));
}

// `much` of the ground here is sand, `pale` of that a beach's (the rest a trail's earth)
// `land`: its colour there without the grains, and its normal
void SandOnLand(vec3 at, float much, float pale, float away, vec3 land, vec3 land_n, inout vec3 color, inout vec3 normal, inout float roughness, out float hollow) {
    vec2 slope = vec2(0.0);
    hollow = 0.0;
    // How far over the water, and how far the waves come
    float over = 9.0, comes = 0.0;
    #if defined(WATER_WETS)
        if (water_lake.z >= 0.0) {
            vec4 map = textureLod(tex34, (at.xz - water_lake.x) * water_lake.y, 0.0);
            over = map.y > -30.0 ? at.y - map.x : 9.0;
            comes = water_lake.z + water_surf.w;
        }
    #endif
    float dry = smoothstep(comes, comes + 0.25, over) * (1.0 - 0.7 * weather_ground.x), bed = smoothstep(0.0, -0.12, over);

    // Ripples: the wind's, a hand apart, on what is dry; the waves', broader, on the bed. In fields, their crests forking
    vec2 off = abs(at.xz - sand_map.xy);
    float near = smoothstep(sand_map.w, sand_map.w - 2.5, max(off.x, off.y)), deep = 0.0, pit = 0.0;
    if (near > 0.0) {
        deep = SandDeep(at.xz);
        if (away < 14.0) {
            const float e = 0.02;
            slope += vec2(SandDeep(at.xz - vec2(e, 0.0)) - SandDeep(at.xz + vec2(e, 0.0)), SandDeep(at.xz - vec2(0.0, e)) - SandDeep(at.xz + vec2(0.0, e))) / (2.0 * e) * near;
            slope *= min(1.0, 1.3 / max(length(slope), 0.001));
            // (lower than what is about it)
            const float r = 0.08;
            pit = deep - 0.25 * (SandDeep(at.xz + vec2(r, r)) + SandDeep(at.xz + vec2(-r, r)) + SandDeep(at.xz + vec2(r, -r)) + SandDeep(at.xz - vec2(r, r)));
            pit = clamp(pit / 0.035, 0.0, 1.0) * near;
        }
        deep *= near;
    }
    float field = smoothstep(-0.10, 0.45, noise(at.xz * 0.23 + 11.0) + 0.45 * noise(at.xz * 0.9)) * max(dry, 0.8 * bed) * pale;
    if (field > 0.0) {
        // (two sets, a little turned against each other and not as far apart, and one gives way to the other every step or so: there crests
        // end, fork and join, as the wind's do. They wind, stand higher here and lower there, and some are missing. One set of straight,
        // even ones looked ploughed, user 12-24)
        vec2 winds = 0.075 * vec2(noise(at.xz * 1.3), noise(at.zx * 1.2 + 9.0)) + 0.022 * vec2(noise(at.xz * 4.1 + 5.0), noise(at.zx * 4.7 + 3.0));
        vec2 on = at.xz + winds + 0.35 * vec2(noise(at.xz * 0.27 + 21.0), noise(at.zx * 0.31 + 17.0));
        const vec2 way1 = vec2(0.829, 0.559), way2 = vec2(0.927, 0.375);
        float apart = mix(0.098, 0.20, bed);
        float p1 = dot(on, way1) * 6.2832 / apart, p2 = dot(on, way2) * 6.2832 / (apart * 1.27) + 1.7;
        float which = smoothstep(-0.14, 0.14, noise(at.xz * 0.83 + 51.0) + 0.4 * noise(at.xz * 2.2 + 8.0));
        float high = 0.30 + 0.70 * smoothstep(-0.45, 0.40, noise(at.xz * 1.7 + 73.0) + 0.5 * noise(at.xz * 4.3 + 29.0));
        float seen = smoothstep(1.9, 0.5, max(fwidth(p1), fwidth(p2))) * field * high * smoothstep(0.012, 0.0, abs(deep));
        const float d = 0.35;
        slope += way1 * ((SandRipple(p1 + d) - SandRipple(p1 - d)) / (2.0 * d) * 0.62 * seen * (1.0 - which));
        slope += way2 * ((SandRipple(p2 + d) - SandRipple(p2 - d)) / (2.0 * d) * 0.62 * seen * which);
        color *= 1.0 + (mix(SandRipple(p1), SandRipple(p2), which) - 0.5) * 0.15 * seen;
    }
    // (the grains are sand, not a gravel's: what is dark in them only half so)
    color = mix(color, land * (dot(color, vec3(0.33)) + dot(land, vec3(0.33))) / max(0.02, 2.0 * dot(land, vec3(0.33))), 0.8 * pale * much);
    // What the wind drives over it, low and in streaks, when it is strong
    float gale = smoothstep(0.45, 1.1, length(weather_wind.xy)) * dry * pale * (1.0 - weather_ground.x);
    if (gale > 0.0) {
        vec2 q = at.xz - weather_wind.zw * 1.5;
        float streak = smoothstep(0.05, 0.6, noise(q * 0.7) + 0.4 * noise(q * 2.9)) * (0.6 + 0.4 * WindGust(at.xz, weather_wind.zw));
        color = mix(color, color * 1.16 + 0.012, gale * streak * 0.7);
        slope *= 1.0 - 0.5 * gale * streak;
    }
    // Pressed in, it is damp and dark; the sky is partly shut out there
    float in_it = clamp(deep / 0.050, 0.0, 1.0);
    color *= 1.0 - (0.10 * in_it + 0.12 * pit) * much;
    hollow = (0.08 * in_it + 0.34 * pit) * much;
    normal = normalize(mix(normal, land_n, 0.75 * in_it * much));  // (pressed smooth)
    color *= 1.0 + 0.05 * clamp(-deep / 0.012, 0.0, 1.0) * much;
    normal = normalize(normal + vec3(slope.x, 0.0, slope.y) * much * -1.0);
}
#endif
