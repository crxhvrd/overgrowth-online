//-----------------------------------------------------------------------------
//           Name: cloud_noise.h
//      Developer: Overgrowth Online (crxhvrd)
//    Description: The two tiling noise textures the volumetric clouds are shaped by (Data/GLSL/clouds.glsl), made on the
//                 processor when a landscape with a live sky first loads. No engine headers: Tools/clouds previews with it.
//                 Volume (RGBA8, kVolume^3):  R heaps (Perlin opened up by Worley), G and B billows (Worley, twice as fine),
//                                             A soft (Perlin)
//                 Weather (RGBA8, kWeather^2): R heaped fields, G sheets, B what kind stands where, A streaks. R and G are
//                                             spread evenly over 0..1, so "above 1 - cover" is that share of the sky
//        License: Apache-2.0, like the rest of the engine (see LICENSE)
//-----------------------------------------------------------------------------
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <thread>
#include <vector>

namespace CloudNoise {

const int kVolume = 128;
const int kWeather = 512;

inline uint32_t Hash(uint32_t x, uint32_t y, uint32_t z, uint32_t seed) {
    uint32_t n = x * 1597334673u ^ y * 3812015801u ^ z * 2798796415u ^ seed * 3266489917u;
    n = (n ^ (n >> 15)) * 2246822519u;
    n = (n ^ (n >> 13)) * 3266489917u;
    return n ^ (n >> 16);
}

inline float Unit(uint32_t h) {
    return (float)(h >> 8) * (1.0f / 16777216.0f);
}

inline float Fade(float t) {
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

inline float Lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

inline float Clamp01(float v) {
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

inline float Gradient(uint32_t h, float x, float y, float z) {
    switch (h % 12u) {
        case 0: return x + y;
        case 1: return -x + y;
        case 2: return x - y;
        case 3: return -x - y;
        case 4: return x + z;
        case 5: return -x + z;
        case 6: return x - z;
        case 7: return -x - z;
        case 8: return y + z;
        case 9: return -y + z;
        case 10: return y - z;
        default: return -y - z;
    }
}

// x, y, z in cells; tiles after `period` cells. About -1..1
inline float Perlin(float x, float y, float z, int period, uint32_t seed) {
    const int ix = (int)std::floor(x), iy = (int)std::floor(y), iz = (int)std::floor(z);
    const float fx = x - ix, fy = y - iy, fz = z - iz;
    const float u = Fade(fx), v = Fade(fy), w = Fade(fz);
    float c[8];
    for (int i = 0; i < 8; ++i) {
        const int ox = i & 1, oy = (i >> 1) & 1, oz = i >> 2;
        const uint32_t h = Hash((uint32_t)((ix + ox) % period), (uint32_t)((iy + oy) % period), (uint32_t)((iz + oz) % period), seed);
        c[i] = Gradient(h, fx - ox, fy - oy, fz - oz);
    }
    return Lerp(Lerp(Lerp(c[0], c[1], u), Lerp(c[2], c[3], u), v), Lerp(Lerp(c[4], c[5], u), Lerp(c[6], c[7], u), v), w);
}

inline float PerlinFbm(float x, float y, float z, int period, int octaves, uint32_t seed) {
    float a = 1.0f, sum = 0.0f, total = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += a * Perlin(x * period, y * period, z * period, period, seed + i);
        total += a;
        a *= 0.5f;
        period *= 2;
    }
    return sum / total;
}

// 1 at a cell's point, 0 a cell away: rounded heaps
inline float Worley(float x, float y, float z, int period, uint32_t seed) {
    x *= period;
    y *= period;
    z *= period;
    const int ix = (int)std::floor(x), iy = (int)std::floor(y), iz = (int)std::floor(z);
    float best = 1.0f;
    for (int oz = -1; oz <= 1; ++oz) {
        for (int oy = -1; oy <= 1; ++oy) {
            for (int ox = -1; ox <= 1; ++ox) {
                const int cx = ix + ox, cy = iy + oy, cz = iz + oz;
                const uint32_t h = Hash((uint32_t)((cx + period) % period), (uint32_t)((cy + period) % period), (uint32_t)((cz + period) % period), seed);
                const float dx = cx + Unit(h) - x, dy = cy + Unit(h * 2654435769u) - y, dz = cz + Unit(h * 1103515245u + 12345u) - z;
                best = std::min(best, dx * dx + dy * dy + dz * dz);
            }
        }
    }
    return 1.0f - std::sqrt(best);
}

inline float WorleyFbm(float x, float y, float z, int period, uint32_t seed) {
    return Worley(x, y, z, period, seed) * 0.625f + Worley(x, y, z, period * 2, seed + 7) * 0.25f + Worley(x, y, z, period * 4, seed + 13) * 0.125f;
}

inline uint8_t Byte(float v) {
    return (uint8_t)(Clamp01(v) * 255.0f + 0.5f);
}

// fn(row) for rows 0 .. count - 1, over `threads`
template <typename F>
void Rows(int count, int threads, F fn) {
    std::atomic<int> next(0);
    auto work = [&] {
        for (int i = next++; i < count; i = next++) {
            fn(i);
        }
    };
    std::vector<std::thread> others;
    for (int i = 1; i < threads; ++i) {
        others.emplace_back(work);
    }
    work();
    for (std::thread& t : others) {
        t.join();
    }
}

inline std::vector<uint8_t> MakeVolume(int threads) {
    std::vector<uint8_t> out((size_t)kVolume * kVolume * kVolume * 4);
    Rows(kVolume, threads, [&](int k) {
        const float z = (k + 0.5f) / kVolume;
        uint8_t* at = &out[(size_t)k * kVolume * kVolume * 4];
        for (int j = 0; j < kVolume; ++j) {
            const float y = (j + 0.5f) / kVolume;
            for (int i = 0; i < kVolume; ++i, at += 4) {
                const float x = (i + 0.5f) / kVolume;
                const float soft = Clamp01(PerlinFbm(x, y, z, 4, 5, 11) * 0.95f + 0.5f);
                const float cells = WorleyFbm(x, y, z, 4, 101);
                // (the Perlin's hollows filled by the cells: joined heaps, not separate balls)
                const float heaps = cells + soft * (1.0f - cells);
                at[0] = Byte((heaps - 0.35f) / 0.60f);
                at[1] = Byte((WorleyFbm(x, y, z, 8, 211) - 0.22f) / 0.50f);
                at[2] = Byte((WorleyFbm(x, y, z, 16, 307) - 0.22f) / 0.50f);
                at[3] = Byte(soft);
            }
        }
    });
    return out;
}

// Every value replaced by its rank, 0 lowest .. 1 highest
inline void SpreadEvenly(std::vector<float>& v) {
    std::vector<uint32_t> order(v.size());
    for (size_t i = 0; i < order.size(); ++i) {
        order[i] = (uint32_t)i;
    }
    std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return v[a] < v[b] || (v[a] == v[b] && a < b); });
    std::vector<float> ranked(v.size());
    for (size_t i = 0; i < order.size(); ++i) {
        ranked[order[i]] = (float)i / (float)(order.size() - 1);
    }
    v.swap(ranked);
}

inline std::vector<uint8_t> MakeWeather(int threads) {
    const size_t count = (size_t)kWeather * kWeather;
    std::vector<float> heaps(count), sheets(count), kind(count), streaks(count);
    Rows(kWeather, threads, [&](int j) {
        const float y = (j + 0.5f) / kWeather;
        for (int i = 0; i < kWeather; ++i) {
            const float x = (i + 0.5f) / kWeather;
            const size_t at = (size_t)j * kWeather + i;
            // (where the air rises: groups of heaps some kilometres across, clear lanes between)
            heaps[at] = PerlinFbm(x, y, 0.37f, 6, 4, 401) * 0.8f + (WorleyFbm(x, y, 0.61f, 26, 433) - 0.5f) * 1.1f;
            sheets[at] = PerlinFbm(x, y, 0.13f, 4, 6, 457);
            kind[at] = PerlinFbm(x, y, 0.77f, 6, 2, 503) * 0.9f + 0.5f;
            streaks[at] = PerlinFbm(x, y, 0.91f, 8, 6, 547) * 0.9f + 0.5f;
        }
    });
    SpreadEvenly(heaps);
    SpreadEvenly(sheets);
    std::vector<uint8_t> out(count * 4);
    for (size_t i = 0; i < count; ++i) {
        out[i * 4 + 0] = Byte(heaps[i]);
        out[i * 4 + 1] = Byte(sheets[i]);
        out[i * 4 + 2] = Byte(kind[i]);
        out[i * 4 + 3] = Byte(streaks[i]);
    }
    return out;
}

}  // namespace CloudNoise
