// Overgrowth Online: the live sky's night (envobject.frag #SKY): the real one, from 1.7 billion measured stars (NASA's Deep Star Maps 2020,
// Tools/nightsky/build.py). Needs live_star; stars_x, stars_y, stars_z: the galaxy's axes (toward its centre, 90 degrees along it, its north
// pole), which go round the sky's pole with the hour (LiveSky::Turn)
uniform sampler2D tex27;   // the Milky Way's light: its length across, its width down, finest in the middle
uniform sampler2D tex28;   // its colour
uniform sampler2D tex29;   // the 23000 brightest stars, one to a cell of an octahedral map: where in it, how blue or red, how bright
uniform int night_maps;    // they are loaded

float night_noise(vec2 x) {
    vec2 i = floor(x), f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    vec4 h = fract(sin(vec4(dot(i, vec2(127.1, 311.7)), dot(i + vec2(1, 0), vec2(127.1, 311.7)), dot(i + vec2(0, 1), vec2(127.1, 311.7)), dot(i + vec2(1, 1), vec2(127.1, 311.7)))) * 43758.5);
    return mix(mix(h.x, h.y, f.x), mix(h.z, h.w, f.x), f.y);
}

// Sharper than the usual four texels, where a texel is as wide as a pixel or wider (Catmull-Rom, in 9 looks)
float night_sharp(vec2 uv) {
    const vec2 kSize = vec2(8192.0, 2048.0);
    vec2 at = uv * kSize, mid = floor(at - 0.5) + 0.5, f = at - mid;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2, p0 = (mid - 1.0) / kSize, p12 = (mid + w2 / w12) / kSize, p3 = (mid + 2.0) / kSize;
    return max(0.0, (textureLod(tex27, vec2(p0.x, p0.y), 0.0).r * w0.x + textureLod(tex27, vec2(p12.x, p0.y), 0.0).r * w12.x + textureLod(tex27, vec2(p3.x, p0.y), 0.0).r * w3.x) * w0.y
                  + (textureLod(tex27, vec2(p0.x, p12.y), 0.0).r * w0.x + textureLod(tex27, p12, 0.0).r * w12.x + textureLod(tex27, vec2(p3.x, p12.y), 0.0).r * w3.x) * w12.y
                  + (textureLod(tex27, vec2(p0.x, p3.y), 0.0).r * w0.x + textureLod(tex27, vec2(p12.x, p3.y), 0.0).r * w12.x + textureLod(tex27, vec2(p3.x, p3.y), 0.0).r * w3.x) * w3.y);
}

vec3 night_glow(vec3 q, float wide) {
    // (the rows: latitude / 90 = (t + t^3) / 2)
    float c = asin(clamp(q.z, -1.0, 1.0)) * (4.0 / 3.14159265), t = 1.1547005 * sinh(asinh(2.5980762 * c) / 3.0);
    vec2 uv = vec2(atan(q.y, q.x) / 6.2831853, 0.5 - 0.5 * t);
    float lod = max(0.0, log2(wide * (8192.0 / 6.2831853)) - 0.4);
    float light = lod < 0.5 ? night_sharp(uv) : textureLod(tex27, uv, lod).r;
    vec3 tone = textureLod(tex28, uv, max(0.0, lod - 3.0)).rgb * 2.0;
    return pow(tone, vec3(1.35)) * (0.13 * pow(max(light * light * 0.30 - 0.0030, 0.0), 1.12));
}

vec3 night_stars(vec3 q, float wide) {
    const float kCells = 512.0;
    vec2 p = q.xy / (abs(q.x) + abs(q.y) + abs(q.z));
    if (q.z < 0.0) p = (1.0 - abs(p.yx)) * vec2(p.x >= 0.0 ? 1.0 : -1.0, p.y >= 0.0 ? 1.0 : -1.0);
    ivec2 base = ivec2(floor((p * 0.5 + 0.5) * kCells - 0.5));
    vec3 sum = vec3(0.0);
    for (int n = 0; n < 4; ++n) {
        ivec2 cell = clamp(base + ivec2(n & 1, n >> 1), ivec2(0), ivec2(511));
        vec4 star = texelFetch(tex29, cell, 0);
        if (star.a <= 0.0) continue;
        vec2 f = (vec2(cell) + star.xy) / kCells * 2.0 - 1.0;
        float z = 1.0 - abs(f.x) - abs(f.y), g = max(-z, 0.0);
        vec3 at = normalize(vec3(f.x + (f.x >= 0.0 ? -g : g), f.y + (f.y >= 0.0 ? -g : g), z));
        float off = length(cross(q, at)), magnitude = 8.0 - 9.5 * star.a;
        // (bright ones a little larger, with a faint skirt; all inside their cells)
        float size = wide * (0.62 + 0.10 * clamp(3.5 - magnitude, 0.0, 5.0)), peak = 0.36 * exp2(-0.8237 * (magnitude - 2.0));
        float light = (exp(-off * off / (size * size)) + 0.012 * exp(-off / (wide * 1.6))) * peak * smoothstep(0.0024, 0.0012, off);
        vec3 tone = star.b < 0.5 ? mix(vec3(0.62, 0.78, 1.0), vec3(1.0), star.b * 2.0) : mix(vec3(1.0), vec3(1.0, 0.70, 0.42), star.b * 2.0 - 1.0);
        sum += tone * light;
    }
    return sum;
}

#include "night_air.glsl"

// The open sky `color` along `d` by night; `open`: how much is seen through the high ice, `wide`: a pixel
vec3 NightSky(vec3 color, vec3 d, float open, float wide) {
    float night = live_star.w;
    if (night <= 0.0) return color;
    vec3 moon = -live_star.xyz;
    float to_moon = acos(clamp(dot(d, moon), -1.0, 1.0)), near = smoothstep(0.03, 0.75, to_moon);
    color = NightAir(color, d.y, night);
    vec3 sum = vec3(0.0);
    if (night_maps != 0 && d.y > -0.05) {
        vec3 q = vec3(dot(d, stars_x), dot(d, stars_y), dot(d, stars_z));
        float air = exp(-0.10 / max(d.y + 0.03, 0.01));  // (the horizon's takes them)
        sum = (night_glow(q, wide) * mix(0.25, 1.0, near) + night_stars(q, wide) * mix(0.3, 1.0, near)) * (air * open);
    }
    // the moon: full, its seas darker, warm while it is low
    const float kSize = 0.0125;
    vec3 tone = mix(vec3(1.0, 0.66, 0.38), vec3(0.96, 0.98, 1.0), smoothstep(0.02, 0.35, moon.y));
    if (to_moon < kSize * 1.5) {
        vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), moon)), up = cross(moon, right);
        vec2 at = vec2(dot(d, right), dot(d, up)) / kSize;
        float seas = smoothstep(0.42, 0.66, night_noise(at * 1.5 + 7.3) * 0.7 + night_noise(at * 4.0 + 3.1) * 0.3);
        float rim = clamp((kSize - to_moon) / max(wide, 0.0004) + 0.5, 0.0, 1.0);
        sum = mix(sum, tone * mix(0.125, 0.050, seas) * open, rim);
    }
    sum += tone * vec3(0.75, 0.88, 1.1) * (0.0060 * exp(-to_moon * 30.0) + 0.0010 * exp(-to_moon * 6.0)) * mix(0.35, 1.0, open);
    return color + sum * night;
}
