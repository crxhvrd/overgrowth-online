// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the moon as the sun lights it (night_sky.glsl). A ball, not a picture: its edge between day and night is where it is for
// the two places in the sky, and its face turns over from its rise to its set. Needs live_star (toward the sun), live_moon (toward the moon;
// how much of a full one's light it gives) and live_pole (the sky's north pole)
const float kMoonSize = 0.0125;  // (as large as the sun's disc)

float moon_spot(vec3 n, vec3 at, float size) {
    vec3 off = n - at;
    return exp(-dot(off, off) / (size * size));
}

// Its seas, where they are: they run into each other, with ragged shores. `n`: x its east, y its north, z toward the Earth
float moon_seas(vec3 n) {
    vec2 at = n.xy;
    vec2 warp = vec2(night_noise(at * 4.0 + 5.7), night_noise(at * 4.0 + 31.2)) - 0.5;
    warp += (vec2(night_noise(at * 11.0 + 2.9), night_noise(at * 11.0 + 47.1)) - 0.5) * 0.45;
    n.xy += warp * 0.16;
    float s = 0.0;
    s += 1.10 * moon_spot(n, vec3(-0.23, 0.54, 0.81), 0.27);              // Imbrium
    s += 1.00 * moon_spot(n, vec3(0.27, 0.47, 0.84), 0.17);               // Serenitatis
    s += 1.10 * moon_spot(n, vec3(0.51, 0.14, 0.85), 0.21);               // Tranquillitatis
    s += 1.00 * moon_spot(n, vec3(0.82, 0.29, 0.49), 0.11);               // Crisium
    s += 0.90 * moon_spot(n, vec3(0.77, -0.14, 0.62), 0.17);              // Fecunditatis
    s += 0.75 * moon_spot(n, vec3(0.55, -0.26, 0.79), 0.10);              // Nectaris
    s += 0.85 * moon_spot(n, vec3(-0.27, -0.36, 0.89), 0.20);             // Nubium
    s += 0.95 * moon_spot(n, vec3(-0.57, -0.41, 0.71), 0.12);             // Humorum
    s += 0.90 * moon_spot(n, vec3(-0.8, 0.26, 0.54), 0.36);               // Procellarum
    s += 0.85 * moon_spot(n, vec3(-0.51, 0.1, 0.85), 0.24);               // Insularum
    s += 0.45 * moon_spot(n, vec3(0.02, 0.83, 0.56), 0.13);               // Frigoris
    return smoothstep(0.22, 0.70, s) * (0.80 + 0.40 * night_noise(at * 7.0 + 12.0));
}

// What it adds to the sky along `d`; `hides`: how much of the stars behind. `night`: 0 by day, when it is pale in the blue
vec3 MoonSeen(vec3 d, float open, float wide, float night, out float hides) {
    vec3 moon = live_moon.xyz;
    hides = 0.0;
    float mu = dot(d, moon);
    if (moon.y < -0.05 || mu < 0.0) return vec3(0.0);
    vec3 right = normalize(cross(moon, live_pole)), up = cross(right, moon);
    vec2 at = vec2(dot(d, right), dot(d, up)) / kMoonSize;
    float r = length(at), away = mu > 0.99 ? r * kMoonSize : acos(min(mu, 1.0));
    vec3 tone = mix(vec3(1.0, 0.66, 0.38), vec3(0.96, 0.98, 1.0), smoothstep(0.02, 0.35, moon.y));
    vec3 sum = tone * vec3(0.75, 0.88, 1.1) * (0.0060 * exp(-away * 30.0) + 0.0010 * exp(-away * 6.0)) * (mix(0.35, 1.0, open) * live_moon.w * night);
    if (r < 1.5) {
        hides = clamp((1.0 - r) * kMoonSize / max(wide, 0.0004) + 0.5, 0.0, 1.0);
        vec3 n = vec3(at, 0.0);
        n = r < 0.995 ? vec3(at, sqrt(1.0 - r * r)) : vec3(at * (0.995 / r), 0.1);
        // the sun as it stands there; dust sends light back evenly: a full moon is as bright at its rim as in its middle
        vec3 sun = vec3(dot(live_star.xyz, right), dot(live_star.xyz, up), -dot(live_star.xyz, moon));
        float rough = night_noise(at * 5.0 + 3.1), slope = dot(n, sun) + (night_noise(at * 9.0 + 17.0) - 0.5) * 0.10;
        float lit = max(slope, 0.0), light = min(2.0 * lit / (lit + n.z + 0.02), 1.15) * smoothstep(0.0, 0.10, slope);
        float face = mix(0.125, 0.058, min(moon_seas(n), 1.1)) * (0.88 + 0.24 * rough);
        face += 0.030 * moon_spot(n, vec3(-0.14, -0.68, 0.72), 0.09) + 0.022 * moon_spot(n, vec3(-0.34, 0.17, 0.92), 0.06);  // (Tycho, Copernicus)
        // (its dark side has the Earth's light, the more the thinner it is: seen by night alone)
        float earth = 0.030 * night * (0.5 + 0.5 * dot(live_star.xyz, moon));
        sum = mix(sum, tone * face * (light + earth) * open, hides);
    }
    return sum;
}
