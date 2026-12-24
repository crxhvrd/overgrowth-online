#version 150
#extension GL_ARB_shading_language_420pack : enable
// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: over the sky and its clouds, before the scene: the fog and the rainbow (Source/Weather/storm.cpp, DrawAir);
//   BOLT: lightning under the clouds
#include "weather_air.glsl"
#include "night_air.glsl"

#pragma bind_out_color
out vec4 out_color;

#if defined(BOLT)
uniform float foot;  // of the clouds
in float across;
in float high;
flat in float bright;

void main() {
    float core = exp(-across * across * 2.2), glow = 0.045 * exp(-across * across * 0.16) * smoothstep(5.0, 3.5, abs(across));
    out_color = vec4(kFlashTint * bright * (core + glow) * (1.0 - smoothstep(foot - 60.0, foot + 160.0, high)), 1.0);  // (its upper end is in the cloud)
}
#else
uniform samplerCube tex2;  // the sky's light (sharp to dull)
uniform vec3 eye;
uniform vec3 view_right;   // (as long as the picture is wide and high a metre ahead)
uniform vec3 view_up;
uniform vec3 view_forward;
uniform vec2 size;
uniform vec4 weather_fog;
uniform vec4 weather_bow;
uniform vec4 weather_flash;
uniform vec4 weather_wind;
uniform vec3 ws_light;
uniform vec4 weather_volume;
uniform sampler2D tex30;   // the fog's volume

void main() {
    vec2 uv = gl_FragCoord.xy / size * 2.0 - 1.0;
    vec3 way = normalize(view_forward + view_right * uv.x + view_up * uv.y);
    vec3 above = textureLod(tex2, vec3(0.0, 1.0, 0.0), 5.0).xyz, light = vec3(0.0);
    float through = 1.0;
    if (weather_fog.x > 0.0) {
        vec4 near_fog = vec4(0.0, 0.0, 0.0, 1.0);
        vec3 from = eye, level = vec3(way.x, max(way.y, 0.0), way.z);
        if (weather_volume.z > 0.0) {
            near_fog = fog_before(tex30, gl_FragCoord.xy * weather_volume.xy, kFogFar);
            from += level * kFogFar;
        }
        through = exp(-fog_thick(weather_fog, weather_wind.zw, from, level, 6000.0));
        float night = 1.0 - smoothstep(0.006, 0.020, dot(above, vec3(0.2126, 0.7152, 0.0722)));
        vec3 sky = NightAir(above * 0.7 + 0.3 * textureLod(tex2, normalize(vec3(way.x, 0.25, way.z)), 4.0).xyz, 0.0, night);
        light = fog_light(sky, weather_bow.rgb * weather_fog.w, dot(way, normalize(ws_light)), weather_flash.w) * (1.0 - through) * near_fog.a + near_fog.rgb;
        through *= near_fog.a;
    }
    if (weather_bow.w > 0.0) {
        light += rainbow(way, normalize(ws_light)) * weather_bow.rgb * (weather_bow.w * gone_shower(eye, way, 7000.0, weather_wind.zw)) * through;
    }
    out_color = vec4(light, through);
}
#endif
