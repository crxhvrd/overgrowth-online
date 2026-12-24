#version 150
#extension GL_ARB_shading_language_420pack : enable
// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: drops, splashes and leaves (Source/Weather/falling.h)

uniform samplerCube tex2;  // the sky's light (sharp to dull)
uniform vec3 ws_light;
uniform vec4 sunlight;

#pragma bind_out_color
out vec4 out_color;

#if defined(LEAF)
#if defined(MOTION)
#pragma bind_out_vel
out vec4 out_vel;
in vec4 taa_clip;
in vec4 taa_prev_clip;
out vec4 out_mv;
#endif
uniform float wet;
#endif

#if defined(LEAF) || defined(FLAKE)
uniform vec3 eye;
uniform sampler2D tex26;  // the clouds' shadows on the land (Source/Graphics/clouds.h, LiveSky::Shade)
uniform vec4 cloud_shade;
uniform vec4 cloud_shade_at;
uniform float cloud_mean;
uniform vec4 weather_flash;  // lightning (weather_air.glsl)

// (as the land has it: envobject.frag, CloudShadow. Without it a passing cloud darkened all but the leaves, user 12-22)
float under_clouds(vec3 pos) {
    if (cloud_shade.w <= 0.0) {
        return 1.0;
    }
    vec2 at = pos.xz - cloud_shade_at.xy * pos.y;
    vec2 off = abs(at - cloud_shade.xy - cloud_shade_at.zw) * cloud_shade.z;
    float left = mix(textureLod(tex26, (at - cloud_shade.xy) * cloud_shade.z, 0.0).r, cloud_mean, smoothstep(0.36, 0.47, max(off.x, off.y)));
    return 1.0 - (1.0 - left) * cloud_shade.w;
}
#if !defined(RT_LIGHTING)
uniform sampler2DShadow tex4;  // the sun's shadow maps, four in one (as weather_fog.frag)
uniform mat4 shadow_matrix[4];
uniform int maps;

// Without traced shadows. The guess by the crowns alone left leaves black in the sunny gaps between them (user 12-23)
float mapped(vec3 at, float guess) {
    for (int i = 0; i < maps; ++i) {
        vec3 m = (shadow_matrix[maps == 1 ? 3 : i] * vec4(at, 1.0)).xyz;
        if (all(greaterThan(m, vec3(0.02))) && all(lessThan(m, vec3(0.98)))) {
            if (maps > 1) {
                m.xy = m.xy * 0.5 + vec2(float(i & 1), float(i >> 1)) * 0.5;
            }
            return textureLod(tex4, vec3(m.xy, m.z + 0.0002), 0.0);
        }
    }
    return guess;
}
#endif
#if defined(RT_LIGHTING)
uniform sampler2D tex21;  // the sun's traced shadow; the depth it was traced for; AO (envobject.frag)
#if defined(RT_GI)
uniform sampler2D tex22;  // the light traced around each pixel: NRD's SH0 (Y, Co, Cg, distance), SH1 (envobject.frag)
uniform sampler2D tex23;

vec3 around(vec4 sh0, vec3 sh1, vec3 n) {
    float y = max(sh0.x * (1.0 / 3.0) + dot(sh1, n), 0.0);
    vec2 co_cg = sh0.yz * ((y + 1e-6) / (max(sh0.x, 0.0) + 1e-6));
    float t = y - co_cg.y;
    return max(vec3(t + co_cg.x, y + co_cg.y, t - co_cg.x), vec3(0.0));
}
#endif
#endif
#endif

#if defined(LEAF)
in vec2 on_leaf;
in vec3 world;
in vec3 normal;
flat in vec4 color;

void main() {
    // its outline: widest below the middle, a point at the end, a stalk; its edge a little toothed
    float along = on_leaf.y * 0.5 + 0.5, side = abs(on_leaf.x);
    float blade = clamp((along - 0.14) / 0.86, 0.0, 1.0);
    float wide = along > 0.14 ? 1.55 * pow(blade, 0.55) * pow(1.0 - blade, 0.85) + 0.02 * sin(blade * 70.0) * step(blade, 0.92) : 0.055;
    if (side > wide) {
        discard;
    }
    float rib = smoothstep(0.045, 0.0, side), veins = smoothstep(0.80, 1.0, sin((blade - side * 0.55) * 42.0)) * 0.5;
    vec3 paint = color.xyz * (1.0 + 0.35 * max(rib, veins)) * mix(1.12, 0.78, side / max(wide, 0.05) * 0.6 + 0.25 * sin(blade * 9.0 + color.x * 60.0));

    paint *= 0.27 * (1.0 - 0.40 * wet);  // (as dark as the land's own colours: the sun is a strong one)
    float sun = color.w, open = mix(0.4, 1.0, color.w);
#if defined(RT_LIGHTING)
    vec4 traced = texelFetch(tex21, ivec2(gl_FragCoord.xy), 0);
    if (traced.g > 0.0 && traced.r >= 0.0) {
        // How far behind it is what the shadow was traced for, in metres (reversed depth): a leaf that lies has the shadow of what it lies
        // on, however it curls; one in the air its own guess. (A share of the distance was 2 cm by one's feet: the near ones stood in the
        // guessed sun in deep shade, user 12-22)
        float gap = length(eye - world) * abs(gl_FragCoord.z / traced.g - 1.0), lies = 1.0 - smoothstep(0.25, 0.80, gap);
        sun = mix(sun, traced.r, lies);
        open = mix(open, min(open, mod(traced.b, 256.0) * (1.0 / 255.0)), lies);
    }
#else
    sun = mapped(world, sun);
    open = mix(0.55, 1.0, sun);
#endif
    sun *= under_clouds(world);

    vec3 n = normalize(normal), v = normalize(eye - world);
    n *= dot(n, v) < 0.0 ? -1.0 : 1.0;
    vec3 l = normalize(ws_light);
    float front = dot(n, l);
    vec3 light = sunlight.xyz * sun * (max(front, 0.0) + max(-front, 0.0) * vec3(0.62, 0.55, 0.22));
    // (what comes from around as the land has it: envobject.frag #NATURAL. The open sky's in full made them glow in the shade)
    vec3 ambient = textureLod(tex2, n, 5.0).xyz * 0.90;
#if defined(RT_LIGHTING) && defined(RT_GI)
    if (traced.g > 0.0) {
        ivec2 pixel = ivec2(gl_FragCoord.xy);
        ambient = min(ambient, around(texelFetch(tex22, pixel, 0), texelFetch(tex23, pixel, 0).xyz, normalize(n + vec3(0.0, 1.0, 0.0))) * 0.90);
        open = min(open, mod(traced.b, 256.0) * (1.0 / 255.0));
    }
#endif
    light += (ambient + textureLod(tex2, vec3(0.0, 1.0, 0.0), 5.0).xyz * 0.38) * open;
    light += vec3(0.80, 0.88, 1.0) * (weather_flash.w * open * (0.72 + 0.45 * dot(n, weather_flash.xyz)));
    vec3 h = normalize(l + v);
    vec3 shine = sunlight.xyz * sun * mix(0.035, 0.16, wet) * pow(max(dot(n, h), 0.0), mix(24.0, 90.0, wet)) * step(0.0, front);
    out_color = vec4(paint * light + shine, 1.0);
#if defined(MOTION)
    out_vel = vec4(0.0, 0.0, 0.0, 1.0);
    out_mv = vec4((taa_clip.xy / taa_clip.w - taa_prev_clip.xy / taa_prev_clip.w) * 0.5, 0.0, 1.0);
#endif
}

#else

in vec2 on_drop;
flat in float seen;
in vec3 to_drop;

#if defined(FLAKE)
in vec3 world;
flat in vec4 bit;  // what was thrown up off the ground: its colour, how much of the sun is let through to it (below 0: a flake)

// The light the ground there has, on something small and round. (In the open sky's and the sun's in full, whatever the shade, it was bright
// specks and white smoke, user 12-24)
vec3 bit_light() {
    float sun = bit.w, open = mix(0.4, 1.0, bit.w);
    vec3 up = vec3(0.0, 1.0, 0.0), sky = textureLod(tex2, up, 5.0).xyz, ambient = sky * 0.90;
#if defined(RT_LIGHTING)
    vec4 traced = texelFetch(tex21, ivec2(gl_FragCoord.xy), 0);
    if (traced.g > 0.0 && traced.r >= 0.0) {
        // (the ground behind it, as far as it is near)
        float gap = length(eye - world) * abs(gl_FragCoord.z / traced.g - 1.0), near = 1.0 - smoothstep(0.8, 2.5, gap);
        sun = mix(sun, traced.r, near);
        open = mix(open, mod(traced.b, 256.0) * (1.0 / 255.0), near);
#if defined(RT_GI)
        ivec2 pixel = ivec2(gl_FragCoord.xy);
        ambient = mix(ambient, min(ambient, around(texelFetch(tex22, pixel, 0), texelFetch(tex23, pixel, 0).xyz, up) * 0.90), near);
#endif
    }
#else
    sun = mapped(world, sun);
    open = mix(0.55, 1.0, sun);
#endif
    sun *= under_clouds(world);
    vec3 l = normalize(ws_light);
    vec3 light = sunlight.xyz * (sun * (0.28 + 0.32 * max(l.y, 0.0) + 0.25 * pow(max(dot(to_drop, l), 0.0), 6.0)));
    light += (ambient + sky * 0.38) * open;
    return light + vec3(0.80, 0.88, 1.0) * (weather_flash.w * open * 0.72);
}
#endif

void main() {
#if defined(SPLASH)
    // a crown of small drops thrown up and out
    float t = seen, a = 0.0;
    for (int i = 0; i < 5; ++i) {
        float k = (float(i) - 2.0) * 0.42;
        vec2 at = vec2(k * (0.5 + 1.1 * t), -0.9 + (2.6 + 0.8 * cos(k * 5.0)) * t - 2.9 * t * t);
        a += smoothstep(0.16, 0.04, length(on_drop - at));
    }
    a = min(a, 1.0) * (1.0 - t) * 0.55;
#elif defined(FLAKE)
    // (seen > 0: a flake or a clump; below: dust)
    float r = dot(on_drop, on_drop);
    if (bit.w >= 0.0) {  // (clumps and grains of snow, sand and mud, and their dust)
        float much = abs(seen) >= 9.0 ? abs(seen) - 10.0 : abs(seen);
        float there = seen > 0.0 ? much * smoothstep(1.0, 0.25, r) : much * (1.0 - r) * (1.0 - r) * step(r, 1.0);
        out_color = vec4(bit.xyz * bit_light(), there);
        return;
    }
    if (seen >= 2.0) {  // (a firefly: a bright point and its glow)
        out_color = vec4(vec3(0.62, 0.95, 0.16) * (0.12 + 1.1 * smoothstep(0.22, 0.0, r)), min(1.0, (seen - 2.0) * 1.6) * smoothstep(1.0, 0.0, r));
        return;
    }
    float a = seen > 0.0 ? seen * smoothstep(1.0, 0.25, r) : -seen * (1.0 - r) * (1.0 - r) * step(r, 1.0);
    vec3 snow = textureLod(tex2, vec3(0.0, 1.0, 0.0), 5.0).xyz * 0.55 + textureLod(tex2, -to_drop, 5.0).xyz * 0.35;
    snow += sunlight.xyz * 0.22 * (0.6 + 0.8 * pow(max(dot(to_drop, normalize(ws_light)), 0.0), 6.0));
    out_color = vec4(snow, a);
    return;
#else
    float a = seen * (1.0 - on_drop.x * on_drop.x) * smoothstep(1.0, 0.4, abs(on_drop.y));
#endif
    // (a drop is a lens: the sky turned over in it, most of it from high up)
    vec3 light = textureLod(tex2, normalize(vec3(to_drop.x, 0.55 - 0.4 * to_drop.y, to_drop.z)), 3.0).xyz;
    light += sunlight.xyz * 0.25 * pow(max(dot(to_drop, normalize(ws_light)), 0.0), 8.0);
    out_color = vec4(light * 1.15, a);
}

#endif
