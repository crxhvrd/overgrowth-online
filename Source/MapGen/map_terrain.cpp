// The land: the arena's own heights in the middle (layout.cpp), a steep bank round it, hills beyond;
// and the pictures the game's terrain is made of. 1024 x 1024 points a metre apart; a pixel's column is
// x + 512, its row 511 - z in the colour, weight and grass pictures, z + 512 in the heights; 22400 is 0 m, 160 a metre.
#include "mapgen.h"
#include "map_png.h"
#include <algorithm>
#include <cmath>

namespace mapgen {

static const int N = 1024;

static int64_t isqrt(int64_t v) {
    int64_t r = (int64_t)std::sqrt((double)v);
    while (r * r > v) --r;
    while ((r + 1) * (r + 1) <= v) ++r;
    return r;
}

// Value noise, whole numbers: 0..65535, `cell` metres between its points
static int noise(uint64_t seed, int x, int z, int cell) {
    auto corner = [&](int i, int j) {
        uint64_t h = seed ^ ((uint64_t)(uint32_t)i * 0x9E3779B97F4A7C15ull) ^ ((uint64_t)(uint32_t)j * 0xC2B2AE3D27D4EB4Full) ^ ((uint64_t)cell << 40);
        h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9ull;
        h = (h ^ (h >> 27)) * 0x94D049BB133111EBull;
        return (int64_t)((h ^ (h >> 31)) & 65535);
    };
    int ux = x + 8192, uz = z + 8192, i = ux / cell, j = uz / cell;
    auto ease = [cell](int f) { int64_t t = (int64_t)f * 4096 / cell; return (t * t / 4096) * (3 * 4096 - 2 * t) / 4096; };
    int64_t fx = ease(ux % cell), fz = ease(uz % cell);
    int64_t a = corner(i, j) * (4096 - fx) + corner(i + 1, j) * fx, b = corner(i, j + 1) * (4096 - fx) + corner(i + 1, j + 1) * fx;
    return (int)((a * (4096 - fz) + b * fz) >> 24);
}

// How far the border is in this direction, cm, and the direction as 0..71 and a part of 256
static int rim_at(const Layout& l, int x, int z, int* sector) {
    static int dx[73], dz[73];
    if (!dx[0]) for (int i = 0; i < 73; ++i) {
        double a = i * 5 * 3.14159265358979323846 / 180;
        dx[i] = (int)std::lround(steady::cos(a) * 16384); dz[i] = (int)std::lround(steady::sin(a) * 16384);
    }
    int lo = 0;
    for (int i = 0; i < 72; ++i) {
        int64_t left = (int64_t)dx[i] * z - (int64_t)dz[i] * x, right = (int64_t)dx[i + 1] * z - (int64_t)dz[i + 1] * x;
        if (left >= 0 && right < 0 && (int64_t)dx[i] * x + (int64_t)dz[i] * z > 0) { lo = i; break; }
    }
    int64_t left = (int64_t)dx[lo] * z - (int64_t)dz[lo] * x, right = (int64_t)dz[lo + 1] * x - (int64_t)dx[lo + 1] * z;
    int64_t sum = left + right, part = sum > 0 ? left * 256 / sum : 0;
    if (sector) *sector = lo;
    return (int)((l.rim[lo] * (256 - part) + l.rim[(lo + 1) % 72] * part) / 256);
}

static int arena_height(const Layout& l, int x, int z) {
    return l.height[at(std::max(-kHalf, std::min(kHalf, x)), std::max(-kHalf, std::min(kHalf, z)))];
}

bool write_terrain(const Layout& l, const std::string& folder, const std::string& name) {
    if (l.field) return true;  // (with its level: field_level.cpp)
    Random land(l.settings, kStreamLand);
    const uint64_t s1 = land.next() | (uint64_t)land.next() << 32, s2 = land.next() | (uint64_t)land.next() << 32, s3 = land.next() | (uint64_t)land.next() << 32;
    std::vector<int> cm((size_t)N * N);
    std::vector<uint8_t> beyond((size_t)N * N);  // metres past the border, up to 255
    for (int row = 0; row < N; ++row) {
        for (int col = 0; col < N; ++col) {
            const int x = col - 512, z = 511 - row;
            const int64_t d = isqrt((int64_t)(x * x + z * z) * 10000);
            const int rim = d > 0 ? rim_at(l, x, z, nullptr) : l.radius;
            int h;
            if (d <= rim + 50 && std::abs(x) <= kHalf && std::abs(z) <= kHalf) {
                h = arena_height(l, x, z);
            } else {
                const int out = (int)(d - rim);
                const int ex = (int)(x * (int64_t)(rim - 50) / std::max<int64_t>(d, 1)), ez = (int)(z * (int64_t)(rim - 50) / std::max<int64_t>(d, 1));
                const int edge = arena_height(l, ex, ez);
                // the bank: 5 to 13 m up over 5 m, too steep to run up
                const int bank = 500 + noise(s1, x, z, 24) * 800 / 65536;
                const int up = std::min(out, 500);
                h = edge + (int)((int64_t)bank * up / 500);
                // and hills, growing over the next 100 m
                const int64_t far_in = std::min(std::max(out - 500, 0), 10000);
                const int64_t hills = (int64_t)(noise(s2, x, z, 256) - 20000) * 3600 / 65536 + (int64_t)(noise(s2, x, z, 128) - 32768) * 1600 / 65536 + (int64_t)(noise(s2, x, z, 64) - 32768) * 600 / 65536;
                h += (int)(hills * far_in / 10000) + (int)((int64_t)(noise(s3, x, z, 8) - 32768) * 90 / 65536 * std::min(far_in, (int64_t)1000) / 1000);
                beyond[(size_t)row * N + col] = (uint8_t)std::min(255, std::max(1, out / 100));
            }
            cm[(size_t)row * N + col] = std::max(-2000, std::min(9000, h));
        }
    }
    std::vector<uint8_t> hm((size_t)N * N * 2), color((size_t)N * N * 3), weight((size_t)N * N * 3), grass((size_t)N * N * 3);
    for (int row = 0; row < N; ++row) {
        for (int col = 0; col < N; ++col) {
            const size_t i = (size_t)row * N + col;
            const int x = col - 512, z = 511 - row, v = 22400 + cm[i] * 8 / 5;
            const size_t k = (size_t)(N - 1 - row) * N + col;  // (the engine reads the heights the other way up than the colours: found by Codex, measured in the game)
            hm[k * 2] = (uint8_t)(v >> 8); hm[k * 2 + 1] = (uint8_t)v;
            const int slope = std::max(std::abs(cm[(size_t)row * N + std::min(N - 1, col + 1)] - cm[(size_t)row * N + std::max(0, col - 1)]),
                                       std::abs(cm[(size_t)std::min(N - 1, row + 1) * N + col] - cm[(size_t)std::max(0, row - 1) * N + col])) / 2;  // cm a metre
            const bool inside = !beyond[i] && std::abs(x) <= kHalf && std::abs(z) <= kHalf;
            const int g = inside ? l.ground[at(x, z)] : kOutside, n = noise(s3, x, z, 5), big = noise(s3, x, z, 40);
            // layers: grass, rock, dirt (red, green, blue) and stony grass (what's left)
            int grassy = 170, rock = 0, dirt = 0;
            if (g == kPath) { dirt = 200; grassy = 25; }
            else if (g == kRamp) { dirt = 130; grassy = 70; }
            else if (g == kPad) { dirt = 70; grassy = 60; }
            else if (n > 44000) { grassy = 60; }
            if (g == kLedge || slope > 55) { rock = std::min(235, 120 + slope); grassy = std::min(grassy, 20); dirt = std::min(dirt, 20); }
            else if (slope > 35) { rock = (slope - 35) * 8; grassy = grassy * (55 - slope) / 20; }
            const int total = std::max(255, grassy + rock + dirt);
            weight[i * 3] = (uint8_t)(grassy * 255 / total); weight[i * 3 + 1] = (uint8_t)(rock * 255 / total); weight[i * 3 + 2] = (uint8_t)(dirt * 255 / total);
            const int rest = 255 - weight[i * 3] - weight[i * 3 + 1] - weight[i * 3 + 2];
            static const int tone[4][3] = {{92, 104, 52}, {128, 122, 112}, {126, 104, 74}, {112, 112, 72}};
            for (int c = 0; c < 3; ++c) {
                int64_t t = (int64_t)tone[0][c] * weight[i * 3] + tone[1][c] * weight[i * 3 + 1] + tone[2][c] * weight[i * 3 + 2] + tone[3][c] * rest;
                t = t * (56000 + big / 4 + n / 16) / 65536 / 255;
                color[i * 3 + c] = (uint8_t)std::max<int64_t>(0, std::min<int64_t>(255, t));
            }
            const bool grows = (g == kOpen || (!inside && beyond[i] > 4 && beyond[i] < 60)) && slope < 30;
            grass[i * 3] = grass[i * 3 + 1] = grass[i * 3 + 2] = (uint8_t)(grows ? std::min(255, 60 + big * 195 / 65536) : 0);
        }
    }
    const std::string base = folder + "/Data/Textures/Terrain/_gen/" + name;
    return write_png(base + "_hm.png", N, N, 1, 16, hm) && write_png(base + "_c.png", N, N, 3, 8, color) &&
           write_png(base + "_w.png", N, N, 3, 8, weight) && write_png(base + "_grass.png", N, N, 3, 8, grass);
}

}  // namespace mapgen
