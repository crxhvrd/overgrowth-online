#version 150
#extension GL_ARB_shading_language_420pack : enable
// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the reflections traced for a pixel in four (mirror_pass.glsl) put on all of them, from those about that face the same way
// and lie on the same surface; added to the picture by how much of a reflection each pixel shows
#pragma bind_out_color
out vec4 out_color;

uniform sampler2D tex0;    // normal, roughness
uniform sampler2D tex1;    // how much of a reflection (its root), how open
uniform samplerCube tex2;  // the sky
uniform sampler2D tex3;    // the traced
uniform sampler2D tex18;   // the depth
uniform vec3 mirror_right;
uniform vec3 mirror_up;
uniform vec3 mirror_forward;
uniform vec2 mirror_pixel;

const float kMirrorSharp = 0.12;  // (mirror_pass.glsl's)

vec3 place(ivec2 px, float depth) {
    vec2 seen = (vec2(px) + 0.5) * mirror_pixel * 2.0 - 1.0;
    return (mirror_forward + mirror_right * seen.x + mirror_up * seen.y) * (0.1 / max(depth, 1e-7));
}

void main() {
    out_color = vec4(0.0);
    ivec2 px = ivec2(gl_FragCoord.xy);
    vec4 share = texelFetch(tex1, px, 0);
    if (dot(share.rgb, vec3(1.0)) <= 0.0) {
        return;
    }
    vec4 surface = texelFetch(tex0, px, 0);
    if (surface.a < kMirrorSharp) {
        return;
    }
    vec3 n = normalize(surface.xyz), here = place(px, texelFetch(tex18, px, 0).r);
    float away = length(here);
    // (a rougher surface blurs what it shows: from farther about, and from what faces a little otherwise)
    float rough = smoothstep(kMirrorSharp, 0.32, surface.a);
    float near_by = mix(0.55, 0.16, rough), alike = mix(220.0, 40.0, rough);
    vec3 sum = vec3(0.0);
    float weight = 0.0;
    ivec2 middle = px >> 1, last = textureSize(tex3, 0) - 1;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            ivec2 q = clamp(middle + ivec2(x, y), ivec2(0), last);
            vec4 t = texelFetch(tex3, q, 0);
            int k = int(t.a + 0.5) - 1;
            if (k < 0) {
                continue;
            }
            ivec2 from = q * 2 + ivec2(k & 1, k >> 1);
            vec2 off = vec2(from - px);
            vec3 there_n = texelFetch(tex0, from, 0).xyz;
            float plane = abs(dot(n, place(from, texelFetch(tex18, from, 0).r) - here)) / (0.004 * away + 0.01);
            float w = exp(-dot(off, off) * near_by - plane) * pow(max(dot(n, there_n), 0.0), alike) + 1e-6;
            sum += t.rgb * w;
            weight += w;
        }
    }
    vec3 seen = weight > 0.0 ? sum / weight : textureLod(tex2, reflect(here / away, n), surface.a * 5.0).xyz * (share.a * share.a);
    out_color = vec4(seen * share.rgb * share.rgb, 0.0);
}
