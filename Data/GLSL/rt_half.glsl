// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// The soft light at half size (bounce light and ambient occlusion: raytrace.cpp's rt_half_light). vk_rt.cpp puts this file in at the top of
// the shaders that ask for a part of it:
//   HALF_PICK     which pixel of its square of four a small pixel stands for (rt_shadow.comp #AO_HALF, rt_gi.comp #HALF)
//   HALF_UPSCALE  the scene's pixels from the small ones (rt_nrd.comp #COMPOSITE #HALF)

#if defined(HALF_PICK)

float Depth(ivec2 p);

// By turns, as a chess board, the nearest and the farthest of the four: a blade of grass and the ground behind it both have a small pixel
// close by, whichever of them fills the square. The sky only where there is nothing else (depth 0). Its place in the square: 0 to 3
ivec2 HalfPick(ivec2 q, ivec2 size, out float depth, out int which) {
    bool nearest = ((q.x + q.y) & 1) == 0;
    depth = 0.0;
    which = 0;
    for (int i = 0; i < 4; ++i) {
        ivec2 c = 2 * q + ivec2(i & 1, i >> 1);
        if (c.x >= size.x || c.y >= size.y) {
            continue;
        }
        float d = Depth(c);
        if (d > 0.0 && (depth <= 0.0 || (nearest ? d > depth : d < depth))) {  // (reversed: the nearer, the larger)
            depth = d;
            which = i;
        }
    }
    return 2 * q + ivec2(which & 1, which >> 1);
}

#endif

#if defined(HALF_UPSCALE)

layout(set = 0, binding = 9, rgba32f) uniform readonly image2D half_raw;      // r which pixel of its four, g its depth
layout(set = 0, binding = 10, rgb10_a2) uniform readonly image2D full_normal;  // NRD's guides, at both sizes
layout(set = 0, binding = 11, rgb10_a2) uniform readonly image2D half_normal;

vec3 HalfNormal(vec4 packed_normal) {  // (rt_nrd.comp's PackNormalRoughness undone)
    vec3 n = vec3(packed_normal.x - packed_normal.y, packed_normal.x + packed_normal.y - 1.0, 0.0);
    n.z = max(0.0, 1.0 - abs(n.x) - abs(n.y));
    n.z = packed_normal.z < 0.5 ? -n.z : n.z;
    return normalize(n);
}

// xyz where the pixel is, w how far ahead of the camera
vec4 HalfPos(mat4 inv_view_proj, ivec2 p, ivec2 size, float depth) {
    vec4 w = inv_view_proj * vec4((vec2(p) + 0.5) / vec2(size) * 2.0 - 1.0, depth, 1.0);
    return vec4(w.xyz, 1.0) / w.w;
}

// The four small pixels about `p`, each by how near its own pixel is on the screen and by whether it lies on the same surface (its height
// over this pixel's plane; which way it faces). Where none does (a thin thing between them): those nearest in depth
void HalfWeights(ivec2 p, ivec2 size, float depth, mat4 inv_view_proj, out ivec2 at[4], out float weight[4]) {
    vec4 here = HalfPos(inv_view_proj, p, size, depth);
    vec3 n = HalfNormal(imageLoad(full_normal, p));
    float tolerance = 0.01 + 0.004 * abs(here.w);
    ivec2 corner = ivec2(floor((vec2(p) + 0.5) * 0.5 - 0.5)), last = (size + 1) / 2 - 1;
    float total = 0.0;
    for (int i = 0; i < 4; ++i) {
        ivec2 q = clamp(corner + ivec2(i & 1, i >> 1), ivec2(0), last);
        at[i] = q;
        weight[i] = 0.0;
        vec2 r = imageLoad(half_raw, q).rg;
        if (r.g <= 0.0) {
            continue;
        }
        int which = int(r.r + 0.5);
        ivec2 s = 2 * q + ivec2(which & 1, which >> 1);
        vec3 to = HalfPos(inv_view_proj, s, size, r.g).xyz - here.xyz;
        vec2 off = vec2(s - p);
        float height = dot(n, to) / tolerance;
        float facing = max(0.0, dot(n, HalfNormal(imageLoad(half_normal, q))));
        float w = exp(-0.35 * dot(off, off));
        w *= exp(-height * height) * (0.05 + facing * facing) + 1e-3 * exp(-60.0 * abs(r.g - depth) / depth) + 1e-7;
        weight[i] = w;
        total += w;
    }
    for (int i = 0; i < 4; ++i) {
        weight[i] /= max(total, 1e-20);
    }
}

#endif
