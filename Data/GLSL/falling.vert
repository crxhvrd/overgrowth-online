#version 150
#extension GL_ARB_shading_language_420pack : enable
// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: what falls through the air: drops, their splashes, leaves (Source/Weather/falling.h)

uniform mat4 view_proj;
uniform vec3 eye;
in vec2 corner;  // (-1 .. 1)

#if defined(LEAF)

#if defined(MOTION)
uniform mat4 taa_view_proj;
uniform mat4 taa_prev_view_proj;
out vec4 taa_clip;
out vec4 taa_prev_clip;
#endif
in vec4 leaf_at;     // where, how large
in vec4 leaf_turn;   // a quaternion
in vec4 leaf_color;  // w how much of the sun it gets
in vec4 leaf_was;    // where it was a frame ago; w how much it is curled
#include "weather_rough.glsl"
uniform vec4 rough_at;
out vec2 on_leaf;
out vec3 world;
out vec3 normal;
flat out vec4 color;

vec3 turned(vec4 q, vec3 v) {
    return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);
}

void main() {
    // (folded along its rib, and bent along its length)
    float curl = leaf_was.w;
    vec3 p = vec3(corner.x * 0.62, abs(corner.x) * 0.22 * curl + corner.y * corner.y * 0.30 * curl, corner.y);
    vec3 n = normalize(vec3(-sign(corner.x) * 0.35 * curl, 1.0, -0.60 * curl * corner.y));
    vec3 at = turned(leaf_turn, p * leaf_at.w);
    vec3 lies = vec3(0.0, RoughLifts(leaf_at.xyz, eye.xz, rough_at), 0.0);  // (on the lumps, not under them)
    world = at + leaf_at.xyz + lies;
    normal = turned(leaf_turn, n);
    on_leaf = corner;
    color = leaf_color;
    gl_Position = view_proj * vec4(world, 1.0);
#if defined(MOTION)
    taa_clip = taa_view_proj * vec4(world, 1.0);
    taa_prev_clip = taa_prev_view_proj * vec4(at + leaf_was.xyz + lies, 1.0);
#endif
}

#else

uniform float pixel;  // a pixel's width a metre away
uniform float time;
in vec4 drop_at;      // where; how long its streak is (a splash: how large)
in vec4 drop_way;     // its way, one long; how much of it is seen (a splash: its age, 0 .. 1)
#if defined(FLAKE)
in vec4 drop_color;   // (falling.frag, bit)
flat out vec4 bit;
out vec3 world;
#endif
out vec2 on_drop;
flat out float seen;
out vec3 to_drop;

void main() {
    vec3 middle = drop_at.xyz, look = middle - eye;
    float away = max(length(look), 0.05);
#if defined(SPLASH)
    vec3 right = normalize(vec3(look.z, 0.0, -look.x)), up = normalize(vec3(0.0, 1.0, 0.0) + 0.35 * cross(right, look / away));
    float size = max(drop_at.w * (0.45 + 0.75 * drop_way.w), pixel * away);
    vec3 at = middle + right * corner.x * size + up * (corner.y * 0.5 + 0.5) * size;
    seen = drop_way.w;
#elif defined(FLAKE)
    // (the air's eddies carry them about, each a little apart; a clump of thrown snow, w below 1, has its own way)
    float size = drop_at.w, much = drop_way.w >= 2.0 ? drop_way.w - 2.0 : drop_way.w;  // (2 and more: a firefly)
    bool sand = drop_way.w == 1.5 || drop_way.w <= -1.0;  // (grains, and their dust: -1 and below)
    if (sand) {
        much = drop_way.w > 0.0 ? 1.0 : drop_way.w + 1.0;
    }
    if (drop_way.w > 0.0 && drop_way.w < 1.0) {
        vec3 p = middle * vec3(0.9, 1.1, 0.9);
        middle += 0.28 * vec3(sin(p.z + time * 1.3) + cos(p.y * 1.7 + time), 0.5 * sin(p.x * 1.3 + time * 0.9), sin(p.y - time * 1.1) + cos(p.x * 1.9 + time * 0.7));
        look = middle - eye;
        away = max(length(look), 0.05);
    }
    // (blurred along its way as long as an eye's blink; never smaller than a pixel: fainter instead)
    vec3 blur = drop_way.w > 0.0 ? drop_way.xyz * 0.009 : vec3(0.0);
    blur -= look / away * dot(blur, look / away);
    if (drop_way.w >= 2.0) {
        size = min(size, 5.0 * pixel * away);  // (a point of light, also close by)
    }
    float wide = max(size, 0.75 * pixel * away), trail = length(blur);
    vec3 up = trail > 0.0001 ? blur / trail : normalize(cross(look, vec3(look.z, 0.0, -look.x)));
    vec3 right = normalize(cross(up, look));
    vec3 at = middle + right * corner.x * wide + up * corner.y * (wide + 0.5 * trail);
    seen = much * min(1.0, size * size / (wide * wide)) * mix(1.0, wide / (wide + 0.5 * trail), 0.6) * smoothstep(0.25, 0.9, away);
    if (drop_way.w >= 2.0) {
        seen += 2.0;
    }
    if (sand) {
        seen += seen > 0.0 ? 10.0 : -10.0;
    }
#else
    // (never thinner than a pixel: fainter instead)
    const float kWide = 0.0014;
    float wide = max(kWide, 0.55 * pixel * away);
    vec3 right = normalize(cross(drop_way.xyz, look));
    vec3 at = middle + right * corner.x * wide + drop_way.xyz * corner.y * 0.5 * drop_at.w;
    seen = drop_way.w * kWide / wide * smoothstep(0.8, 3.0, away);
#endif
    on_drop = corner;
    to_drop = look / away;
#if defined(FLAKE)
    bit = drop_color;
    world = at;
#endif
    gl_Position = view_proj * vec4(at, 1.0);
}

#endif
