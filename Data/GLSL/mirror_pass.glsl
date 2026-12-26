// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: reflections traced in a pass of their own (Source/Graphics/mirror_pass.cpp), from what the colour pass left of each
// pixel's surface (#MIRROR_GUIDES): its normal and roughness, how much of a reflection it shows, how open it is around.
//   envobject.frag #MIRROR_PASS has this for its main: what a ray meets is lit by all that a surface is drawn by (rt_hit.glsl).
//   mirror_turn 0..3: a pixel in four, another each frame; mirror_spread.frag shares them out. -1: every pixel, what is all but a mirror
uniform vec3 mirror_right;  // (a pixel's place a metre ahead, from the picture's middle)
uniform vec3 mirror_up;
uniform vec3 mirror_forward;
uniform vec2 mirror_pixel;  // 1 / the picture's size
uniform int mirror_turn;

const float kMirrorSharp = 0.12;  // (mirror_spread.frag's)

// How much of the light that comes from there gets to the eye, as the colour pass has the air (NaturalHaze)
vec3 MirrorAir(vec3 relative, vec2 at) {
    #if defined(NATURAL)
        float all = length(relative), far = all * all / (all + 500.0);
        vec3 through = exp(-vec3(0.00024, 0.00032, 0.00048) * far);
        if (weather_fog.x > 0.0) {
            vec3 way = relative / max(all, 0.001);
            #if defined(LIVE_CLOUD_SHADOWS)
                if (weather_volume.z > 0.0) {
                    through *= fog_before(tex30, at * weather_volume.xy, all).a;
                    if (all > kFogFar) {
                        through *= exp(-fog_thick(weather_fog, weather_wind.zw, cam_pos + way * kFogFar, way, all - kFogFar));
                    }
                    return through;
                }
            #endif
            through *= exp(-fog_thick(weather_fog, weather_wind.zw, cam_pos, way, all));
        }
        return through * (UnderWater(vec3(1.0), relative, cam_pos) - UnderWater(vec3(0.0), relative, cam_pos));
    #else
        return vec3(1.0 - GetHazeAmount(relative, haze_mult));
    #endif
}

void main() {
    out_color = vec4(0.0);
    ivec2 px = ivec2(gl_FragCoord.xy);
    vec4 share = vec4(0.0), surface = vec4(0.0);
    float which = 0.0;
    if (mirror_turn < 0) {
        share = texelFetch(tex1, px, 0);
        if (dot(share.rgb, vec3(1.0)) <= 0.0) {
            return;
        }
        surface = texelFetch(tex0, px, 0);
        if (surface.a >= kMirrorSharp) {
            return;
        }
    } else {
        // (this frame's of the four; where that one has nothing to mirror, the next that has)
        ivec2 last = textureSize(tex1, 0) - 1;
        bool found = false;
        for (int i = 0; i < 4 && !found; ++i) {
            int k = (mirror_turn + i) & 3;
            ivec2 at = min(px * 2 + ivec2(k & 1, k >> 1), last);
            share = texelFetch(tex1, at, 0);
            if (dot(share.rgb, vec3(1.0)) > 0.0) {
                surface = texelFetch(tex0, at, 0);
                if (surface.a >= kMirrorSharp) {
                    found = true;
                    which = float(k + 1);
                    px = at;
                }
            }
        }
        if (!found) {
            return;
        }
    }
    vec2 at = vec2(px) + 0.5, seen = at * mirror_pixel * 2.0 - 1.0;
    vec3 relative = (mirror_forward + mirror_right * seen.x + mirror_up * seen.y) * LinearizeDepth(texelFetch(tex18, px, 0).r);
    vec3 n = normalize(surface.xyz), way = reflect(normalize(relative), n);
    vec3 open_sky = textureLod(spec_cubemap, way, surface.a * 5.0).xyz * (share.a * share.a);
    vec3 traced = RtReflect(cam_pos + relative, n, way, surface.a, open_sky) * MirrorAir(relative, at);
    out_color = mirror_turn < 0 ? vec4(traced * share.rgb * share.rgb, 0.0) : vec4(traced, which);
}
