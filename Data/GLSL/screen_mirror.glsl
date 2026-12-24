// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: reflections out of the picture itself, with ray tracing off (envobject.frag): the water's out of this frame's,
// a puddle's out of the last one's (Source/Graphics/last_frame.h), as the ground is drawn before there is a picture
#ifndef SCREEN_MIRROR_GLSL
#define SCREEN_MIRROR_GLSL

float LinearizeDepth(float z);  // (envobject.frag's)

// What a picture shows where the look goes on from a place `from` that mirrors. `seen_by`: the matrix it was drawn with. `sure`: 0 where it knows nothing
vec3 ScreenMirror(vec3 from, vec3 way, mat4 seen_by, sampler2D picture, sampler2D depths, out float sure) {
    float jump = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    float before = 0.0, go = 0.15 + 0.012 * length(from - cam_pos), at = go * (0.75 + 0.25 * jump);
    vec2 uv = vec2(0.0);
    bool hidden = false;
    sure = 0.0;
    for (int i = 0; i < 26; ++i) {
        vec4 p = seen_by * vec4(from + way * at, 1.0);
        if (p.w <= 0.0) {
            break;
        }
        vec2 now = p.xy / p.w * 0.5 + 0.5;
        if (now.x < 0.0 || now.x > 1.0 || now.y < 0.0 || now.y > 1.0) {
            // (out of the picture: its rim goes on a little, as long as the look doesn't end far beyond it)
            p = seen_by * vec4(from + way * 400.0, 1.0);
            now = p.w > 0.0 ? p.xy / p.w * 0.5 + 0.5 : vec2(-9.0);
            uv = clamp(now, vec2(0.003), vec2(0.997));
            vec2 over = abs(now - uv);
            sure = smoothstep(0.55, 0.05, over.x) * smoothstep(0.40, 0.03, over.y);
            return textureLod(picture, uv, 0.0).xyz;
        }
        uv = now;
        float behind = LinearizeDepth(p.z / p.w) - LinearizeDepth(textureLod(depths, uv, 0.0).r);
        hidden = behind > 0.0;
        if (hidden && behind < go * 1.6 + 0.3) {
            // (between the last two steps, by halves)
            float near_end = before, far_end = at;
            for (int k = 0; k < 5; ++k) {
                float half_way = 0.5 * (near_end + far_end);
                p = seen_by * vec4(from + way * half_way, 1.0);
                vec2 there = p.xy / p.w * 0.5 + 0.5;
                if (LinearizeDepth(p.z / p.w) > LinearizeDepth(textureLod(depths, there, 0.0).r)) {
                    far_end = half_way;
                    uv = there;
                } else {
                    near_end = half_way;
                }
            }
            sure = 1.0;
            break;
        }
        before = at;
        go *= 1.33;
        at += go;
    }
    if (sure == 0.0 && before > 40.0) {
        sure = hidden ? 0.6 : 1.0;  // the sky or the far hills
    }
    return textureLod(picture, uv, 0.0).xyz;
}

#endif
