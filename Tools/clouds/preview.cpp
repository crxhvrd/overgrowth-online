// Previews the game's volumetric clouds without the game or the graphics card: preview.py turns Data/GLSL/natural_sky.glsl's air
// and Data/GLSL/clouds.glsl into bin/sky.inl (C++ against glm), this draws a few skies with it. Runs at idle priority.
// Usage: preview.exe <out.ppm> <width of a picture> <steps> [only this preset]
#define NOMINMAX
#include <glm/glm.hpp>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <string>
#include <vector>

#include "../../Source/Graphics/cloud_noise.h"

extern "C" __declspec(dllimport) void* __stdcall GetCurrentProcess();
extern "C" __declspec(dllimport) int __stdcall SetPriorityClass(void*, unsigned long);

using namespace glm;

static std::vector<uint8_t> g_volume[4], g_weather;

static std::vector<uint8_t> Halved(const std::vector<uint8_t>& in, int size) {
    const int half = size / 2;
    std::vector<uint8_t> out((size_t)half * half * half * 4);
    for (int k = 0; k < half; ++k)
        for (int j = 0; j < half; ++j)
            for (int i = 0; i < half; ++i)
                for (int c = 0; c < 4; ++c) {
                    int sum = 0;
                    for (int n = 0; n < 8; ++n)
                        sum += in[(((size_t)(k * 2 + (n >> 2)) * size + j * 2 + ((n >> 1) & 1)) * size + i * 2 + (n & 1)) * 4 + c];
                    out[(((size_t)k * half + j) * half + i) * 4 + c] = (uint8_t)(sum / 8);
                }
    return out;
}

static vec4 Volume(vec3 p, float lod) {
    const int level = std::max(0, std::min(3, (int)(lod + 0.5f))), size = CloudNoise::kVolume >> level;
    const uint8_t* data = g_volume[level].data();
    const float x = (p.x - std::floor(p.x)) * size - 0.5f, y = (p.y - std::floor(p.y)) * size - 0.5f, z = (p.z - std::floor(p.z)) * size - 0.5f;
    const int ix = (int)std::floor(x), iy = (int)std::floor(y), iz = (int)std::floor(z);
    const float fx = x - ix, fy = y - iy, fz = z - iz;
    float r[4] = {};
    for (int n = 0; n < 8; ++n) {
        const int ox = n & 1, oy = (n >> 1) & 1, oz = n >> 2;
        const float w = (ox ? fx : 1 - fx) * (oy ? fy : 1 - fy) * (oz ? fz : 1 - fz);
        const uint8_t* t = data + (((size_t)((iz + oz) & (size - 1)) * size + ((iy + oy) & (size - 1))) * size + ((ix + ox) & (size - 1))) * 4;
        for (int c = 0; c < 4; ++c) r[c] += w * t[c];
    }
    return vec4(r[0], r[1], r[2], r[3]) * (1.0f / 255.0f);
}

static vec4 Weather(vec2 p) {
    const int size = CloudNoise::kWeather;
    const float x = (p.x - std::floor(p.x)) * size - 0.5f, y = (p.y - std::floor(p.y)) * size - 0.5f;
    const int ix = (int)std::floor(x), iy = (int)std::floor(y);
    const float fx = x - ix, fy = y - iy;
    float r[4] = {};
    for (int n = 0; n < 4; ++n) {
        const int ox = n & 1, oy = n >> 1;
        const float w = (ox ? fx : 1 - fx) * (oy ? fy : 1 - fy);
        const uint8_t* t = &g_weather[((size_t)((iy + oy) & (size - 1)) * size + ((ix + ox) & (size - 1))) * 4];
        for (int c = 0; c < 4; ++c) r[c] += w * t[c];
    }
    return vec4(r[0], r[1], r[2], r[3]) * (1.0f / 255.0f);
}

#define OUT(T) T&
#define CLOUD_VOLUME(p, lod) Volume(p, lod)
#define CLOUD_WEATHER(p, lod) Weather(p)
#include "bin/sky.inl"

struct Preset {
    const char* name;
    float cover, kind, base, dark, streaks;
    float sun_height;  // degrees
    float pitch;
    float eye = 2.0f;  // the camera's height
};

static const Preset kPresets[] = {
    {"fair", 0.32f, 0.48f, 1300, 0.0f, 0.5f, 42, 16},
    {"broken", 0.58f, 0.42f, 1200, 0.1f, 0.3f, 42, 16},
    {"towers", 0.42f, 0.74f, 1100, 0.15f, 0.4f, 38, 16},
    {"rolls", 0.78f, 0.22f, 900, 0.25f, 0.0f, 42, 16},
    {"rain", 1.0f, 0.15f, 600, 0.85f, 0.0f, 42, 16},
    {"thunder", 0.50f, 0.96f, 900, 0.7f, 0.2f, 35, 16},
    {"evening", 0.42f, 0.50f, 1300, 0.0f, 0.6f, 6, 12},
    {"overhead", 0.42f, 0.50f, 1300, 0.0f, 0.4f, 42, 62},
    {"near", 0.45f, 0.50f, 1300, 0.0f, 0.4f, 42, 8, 1150},
    {"among", 0.45f, 0.50f, 1300, 0.0f, 0.4f, 42, 0, 1750},
    {"above", 0.45f, 0.50f, 1300, 0.0f, 0.4f, 42, -14, 3600},
    {"dusk1", 0.42f, 0.50f, 1300, 0.0f, 0.6f, 10, 14},
    {"dusk2", 0.42f, 0.50f, 1300, 0.0f, 0.6f, 4, 14},
    {"dusk3", 0.42f, 0.50f, 1300, 0.0f, 0.6f, 1, 14},
    {"dusk4", 0.42f, 0.50f, 1300, 0.0f, 0.6f, -1, 14},
    {"dusk5", 0.42f, 0.50f, 1300, 0.0f, 0.6f, -3, 14},
    {"dusk6", 0.42f, 0.50f, 1300, 0.0f, 0.6f, -6, 14},
    {"dusk7", 0.42f, 0.50f, 1300, 0.0f, 0.6f, -11, 14},
    {"dusk8", 0.42f, 0.50f, 1300, 0.0f, 0.6f, -45, 14},
    {"rain_above", 1.0f, 0.15f, 600, 0.85f, 0.0f, 42, -10, 2600},
};

static float Film(float c) {
    c = std::max(0.0f, c * 0.62f);
    c = c * (2.51f * c + 0.03f) / (c * (2.43f * c + 0.59f) + 0.14f);
    return std::pow(std::min(1.0f, c), 1.0f / 2.2f);
}

int main(int argc, char** argv) {
    if (argc < 4) return 1;
    SetPriorityClass(GetCurrentProcess(), 0x40);  // idle
    const int threads = std::max(1, (int)std::thread::hardware_concurrency() - 4);
    auto t0 = std::chrono::steady_clock::now();
    g_volume[0] = CloudNoise::MakeVolume(threads);
    g_weather = CloudNoise::MakeWeather(threads);
    printf("noise: %.0f ms on %d threads\n", std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count(), threads);
    for (int i = 1; i < 4; ++i) g_volume[i] = Halved(g_volume[i - 1], CloudNoise::kVolume >> (i - 1));

    const int w = atoi(argv[2]), h = w * 9 / 16, steps = atoi(argv[3]);
    std::vector<Preset> list;
    for (const Preset& p : kPresets)
        if (argc < 5 ? p.eye < 100.0f && std::string(p.name).compare(0, 4, "dusk") != 0 : std::string(argv[4]) == p.name || (std::string(argv[4]) == "flight" && p.eye > 100.0f) || (std::string(argv[4]) == "dusk" && std::string(p.name).compare(0, 4, "dusk") == 0)) list.push_back(p);
    // ("fair:rain": eight moments of that change; "fair>rain": of a front, from 12 km off to right overhead, seen as it comes)
    const std::string asked = argc > 4 ? argv[4] : "";
    const size_t colon = asked.find_first_of(":>");
    const bool sweeps = colon != std::string::npos && asked[colon] == '>';
    std::vector<Preset> ends;
    if (colon != std::string::npos) {
        for (const std::string& name : {asked.substr(0, colon), asked.substr(colon + 1)})
            for (const Preset& p : kPresets)
                if (name == p.name) ends.push_back(p);
        if (ends.size() != 2) return 1;
        list.assign(8, ends[0]);
    }
    const int cols = list.size() > 1 ? 2 : 1, rows = ((int)list.size() + cols - 1) / cols;
    std::vector<uint8_t> out((size_t)w * cols * h * rows * 3);
    for (size_t n = 0; n < list.size(); ++n) {
        const Preset& s = list[n];
        const float rad = 3.14159265f / 180.0f, look = 0.0f, side = (std::string(s.name).compare(0, 4, "dusk") == 0 ? 22.0f : 70.0f) * rad;
        const vec3 star = vec3(std::sin(side) * std::cos(s.sun_height * rad), std::sin(s.sun_height * rad), -std::cos(side) * std::cos(s.sun_height * rad));
        CloudSky c;
        // (LiveSky::Lights)
        auto ease = [](float from, float to, float x) { x = std::max(0.0f, std::min(1.0f, (x - from) / (to - from))); return x * x * (3.0f - 2.0f * x); };
        c.star = star;
        c.power.x = star.y > -0.32f ? std::exp(3.9f * ease(0.03f, -0.17f, star.y)) : 0.0f;
        c.moon = vec3(0.0f) - star;
        c.power.y = c.power.w = 0.15f * ease(0.02f, -0.15f, star.y);
        const vec3 sun = star.y > -0.05f ? star : -star;
        c.cover = s.cover; c.kind = s.kind; c.base = s.base; c.dark = s.dark; c.streaks = s.streaks;
        c.one = vec4(s.cover, s.kind, s.base, 0.0f);
        c.other = vec4(0.0f, 0.0f, 0.0f, 1.0f);
        if (!ends.empty()) {  // (clouds.cpp's Ease and DrawTiles)
            const Preset& to = ends[1];
            const float x = n / 7.0f, k = smoothstep(0.0f, 1.0f, x);
            c.one.w = smoothstep(0.1f, 1.0f, x);
            c.other = vec4(to.cover, to.kind, to.base, 1.0f - smoothstep(0.0f, 0.9f, x));
            c.cover = mix(s.cover, to.cover, k); c.kind = mix(s.kind, to.kind, k); c.base = mix(s.base, to.base, k);
            c.dark = mix(s.dark, to.dark, k); c.streaks = mix(s.streaks, to.streaks, k);
        }
        c.front = vec4(0.0f);
        c.darks = vec2(s.dark, ends.empty() ? s.dark : ends[1].dark);
        if (sweeps) {
            const float line = -12000.0f + 15000.0f * n / 7.0f, k = clamp(line / 4500.0f + 0.5f, 0.0f, 1.0f);
            c.front = vec4(0.0f, 1.0f, line, 1.0f / 4500.0f);
            c.one.w = c.other.w = 0.0f;
            c.cover = mix(s.cover, ends[1].cover, k); c.kind = mix(s.kind, ends[1].kind, k); c.base = mix(s.base, ends[1].base, k);
            c.dark = mix(s.dark, ends[1].dark, k); c.streaks = mix(s.streaks, ends[1].streaks, k);
        }
        c.drift = vec2(3100.0f, 900.0f); c.growth = 0.0f; c.lean = vec2(0.96f, 0.28f); c.eye = vec3(0.0f, s.eye, 0.0f);
        vec3 sun_light, sky_light;
        cloud_lights(c, sun, sun_light, sky_light);
        t0 = std::chrono::steady_clock::now();
        double covered = 0;
        std::vector<double> row_cover(h);
        CloudNoise::Rows(h, threads, [&](int y) {
            for (int x = 0; x < w; ++x) {
                const float fx = ((x + 0.5f) / w * 2 - 1) * std::tan(39 * rad), fy = (1 - (y + 0.5f) / h * 2) * std::tan(39 * rad) * 9 / 16;
                const float cp = std::cos(s.pitch * rad), sp = std::sin(s.pitch * rad);
                vec3 d = normalize(vec3(fx, sp + fy * cp, -(cp - fy * sp)));
                vec3 color = vec3(0.10f, 0.13f, 0.06f);
                float clear = 1.0f;
                if (d.y > 0) {
                    color = cloud_sky(c, d, sun, sun_light, sky_light, CloudNoise::Unit(CloudNoise::Hash(x, y, 3, 1)), steps, clear);
                    // (the sky's own drawing, envobject.frag #SKY #NATURAL)
                    const vec3 kLuma(0.2126f, 0.7152f, 0.0722f);
                    float bright = dot(color, kLuma), sunny = (1 - clear) * smoothstep(0.46f, 0.88f, bright) * smoothstep(0.02f, 0.10f, d.y);
                    color = mix(color, vec3(1.03f, 1.0f, 0.965f) * bright, 0.5f * sunny);
                    float away = std::acos(clamp(dot(d, star), -1.0f, 1.0f));
                    vec3 warm = mix(vec3(1.0f, 0.72f, 0.42f), vec3(1.0f, 0.95f, 0.86f), smoothstep(0.05f, 0.55f, star.y)) * (star.y > -0.05f ? 1.0f : 0.0f);
                    float open = smoothstep(0.15f, 0.9f, clear);
                    color += (s.eye > 100.0f ? 0.0f : 1.0f) * warm * (60 * open * smoothstep(0.0125f, 0.0095f, away) + (1.7f * std::exp(-away * 42) + 0.38f * std::exp(-away * 7)) * mix(0.35f, 1.0f, open));
                }
                if (d.y <= 0 && s.eye > 100.0f) {
                    float far = 0;
                    vec3 c_light = cloud_layer(c, d, sun, sun_light, sky_light, 1.0f - smoothstep(-0.16f, -0.05f, c.star.y), CloudNoise::Unit(CloudNoise::Hash(x, y, 3, 1)), steps, clear, far);
                    color = vec3(0.05f, 0.09f, 0.04f) * clear + c_light;
                }
                row_cover[y] += 1 - clear;
                uint8_t* px = &out[(((size_t)(n / cols) * h + y) * w * cols + (n % cols) * w + x) * 3];
                px[0] = (uint8_t)(Film(color.x) * 255 + 0.5f);
                px[1] = (uint8_t)(Film(color.y) * 255 + 0.5f);
                px[2] = (uint8_t)(Film(color.z) * 255 + 0.5f);
            }
        });
        for (double r : row_cover) covered += r;
        printf("%s: %.1f s, covered %.2f, sun %.2f %.2f %.2f sky %.2f %.2f %.2f\n", s.name, std::chrono::duration<float>(std::chrono::steady_clock::now() - t0).count(),
               covered / (w * h), sun_light.x, sun_light.y, sun_light.z, sky_light.x, sky_light.y, sky_light.z);
    }
    FILE* f = fopen(argv[1], "wb");
    fprintf(f, "P6\n%d %d\n255\n", w * cols, h * rows);
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
    return 0;
}
