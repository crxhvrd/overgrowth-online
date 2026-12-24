// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the wind's waves. Their spectrum is the one measured on real water (JONSWAP): how high they are, how long and how steep
// follows from the wind and from how far it has come over the water. Three pictures of them, each a square that repeats: long waves (the sea's),
// middle ones, short ones; made anew every frame by a Fourier transform, on the worker threads
#include "inside.h"

#include <Graphics/camera.h>
#include <Graphics/graphics.h>
#include <Graphics/model.h>
#include <Graphics/shaders.h>
#include <Graphics/sky.h>
#include <Graphics/textures.h>
#include <Internal/profiler.h>
#include <Internal/timer.h>
#include <Math/vec2math.h>
#include <Math/vec3math.h>
#include <Objects/envobject.h>
#include <Threading/job_system.h>
#include <Weather/air.h>

#include <complex>
#include <string>

extern Timer game_timer;

namespace Water {

std::vector<vec4> g_now;

namespace {

typedef std::complex<float> Pair;
const int kN = 128;
const float kPi = 3.14159265f, kG = 9.81f;
const int kTiles = 3;
const float kWide[kTiles] = {211.0f, 31.3f, 5.3f};
const float kLongest[kTiles + 1] = {400.0f, 14.0f, 1.1f, 0.09f};  // (which waves are in which)

struct Tile {
    std::vector<Pair> seed;     // each wave's own height and place, 1 on the average
    std::vector<float> beats;   // radians a second
    std::vector<float> high;    // metres, in this wind
    std::vector<float> high_to;
    std::vector<float> data;    // height, slope x, slope z, how much it curves: as in the picture
    TextureRef map;
    float steep = 0.0f;         // the mean square of its slopes
    float tall = 0.0f;          // ... of its heights, rooted
};
Tile g_tiles[kTiles];
std::vector<float> g_made[kTiles];  // (the next frame's, made while this one is drawn; then they are swapped)
Jobs::Group g_making;               // (last: it is waited for before what it writes goes)
std::vector<Pair> g_turns;      // (the transform's)
vec2 g_wind(1e9f, 0.0f);        // the one the waves were made for
float g_next = 0.0f;            // seconds until the map of their heights is made anew
bool g_ready = false;  // (g_made is whole, not shown yet)
bool g_begun = false;
TextureRef g_now_map;
float g_now_cold = 0.0f;  // (Cold() as it was made)
float g_far = 1.0f;             // the longest way the wind has over this water

// Energy of waves of each length: metres2 per (1 / metre). `far`: the way the wind has come
float Spectrum(float k, float wind, float far) {
    const float x = kG * std::max(1.0f, far) / (wind * wind);
    const float peak = std::max(0.13f * kG / wind, 3.5f * kG / wind * std::pow(x, -0.33f));  // (at its longest: fully grown)
    const float alpha = 0.076f * std::pow(x, -0.22f), f = std::sqrt(kG * k) / (2.0f * kPi);
    const float r = peak / f, wide = f < peak ? 0.07f : 0.09f, off = (f / peak - 1.0f) / wide;
    const float r4 = r * r * r * r;
    if (r4 > 40.0f) {
        return 0.0f;
    }
    const float e = std::max(0.0081f, alpha) * kG * kG / (std::pow(2.0f * kPi, 4.0f) * f * f * f * f * f) * std::exp(-1.25f * r4) * std::pow(3.3f, std::exp(-0.5f * off * off));
    return e * 0.25f / kPi * std::sqrt(kG / k);
}

// How high the waves of one of the pictures are (the root of the mean square)
float Tall(int tile, float wind, float far) {
    const float k0 = 2.0f * kPi / kLongest[tile], k1 = 2.0f * kPi / kLongest[tile + 1];
    float sum = 0.0f;
    const int steps = 24;
    const float grows = std::pow(k1 / k0, 1.0f / steps);
    for (float k = k0; k < k1 * 0.999f; k *= grows) {
        sum += Spectrum(k * std::sqrt(grows), wind, far) * k * (grows - 1.0f);
    }
    return std::sqrt(sum);
}

void Begin() {
    unsigned h = 0x9E3779B1u;
    const auto pick = [&h]() {
        h = h * 1664525u + 1013904223u;
        return ((h >> 8) + 0.5f) / 16777216.0f;
    };
    g_turns.resize(kN / 2);
    for (int i = 0; i < kN / 2; ++i) {
        g_turns[i] = Pair(std::cos(2.0f * kPi * i / kN), std::sin(2.0f * kPi * i / kN));
    }
    for (int t = 0; t < kTiles; ++t) {
        Tile& tile = g_tiles[t];
        tile.seed.resize(kN * kN);
        tile.beats.resize(kN * kN);
        tile.high.assign(kN * kN, 0.0f);
        tile.high_to.assign(kN * kN, 0.0f);
        tile.data.assign(kN * kN * 4, 0.0f);
        for (int i = 0; i < kN * kN; ++i) {
            const int a = i % kN, b = i / kN;
            const float kx = 2.0f * kPi * (a < kN / 2 ? a : a - kN) / kWide[t], kz = 2.0f * kPi * (b < kN / 2 ? b : b - kN) / kWide[t], k = std::sqrt(kx * kx + kz * kz);
            const float size = std::sqrt(-std::log(pick())), turn = 2.0f * kPi * pick();
            tile.seed[i] = Pair(size * std::cos(turn), size * std::sin(turn));
            // (the shortest are drawn tight by the water's skin)
            tile.beats[i] = std::sqrt(kG * k + 7.4e-5f * k * k * k);
        }
    }
}

// The waves' heights in this wind
void Blow(const vec2& wind, bool at_once) {
    const float speed = std::max(0.35f, length(wind));
    const vec2 way = length(wind) > 0.01f ? wind / length(wind) : vec2(1.0f, 0.0f);
    for (int t = 0; t < kTiles; ++t) {
        Tile& tile = g_tiles[t];
        const float step = 2.0f * kPi / kWide[t], k0 = 2.0f * kPi / kLongest[t], k1 = 2.0f * kPi / kLongest[t + 1];
        tile.steep = tile.tall = 0.0f;
        for (int i = 0; i < kN * kN; ++i) {
            const int a = i % kN, b = i / kN;
            float high = 0.0f;
            if (a != kN / 2 && b != kN / 2) {
                const float kx = step * (a < kN / 2 ? a : a - kN), kz = step * (b < kN / 2 ? b : b - kN), k = std::sqrt(kx * kx + kz * kz);
                if (k >= k0 && k < k1) {
                    // (most of them go with the wind; a few come back from the banks)
                    const float with = (kx * way[0] + kz * way[1]) / k, spread = (with > 0.0f ? 0.93f * 0.8488f * with * with * with * with : 0.0f) + 0.07f / (2.0f * kPi);
                    const float energy = Spectrum(k, speed, g_far) * spread / k * step * step;
                    high = std::sqrt(2.0f * energy);
                    tile.tall += energy;
                    tile.steep += energy * k * k;
                }
            }
            tile.high_to[i] = high;
            if (at_once) {
                tile.high[i] = high;
            }
        }
        tile.tall = std::sqrt(tile.tall);
    }
    g_wind = wind;
}

// One line of the transform, in place
void Line(Pair* v, int step) {
    Pair line[kN];
    for (int i = 0, j = 0; i < kN; ++i) {
        line[j] = v[(size_t)i * step];
        int bit = kN >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
    }
    for (int len = 2; len <= kN; len <<= 1) {
        const int half = len / 2, jump = kN / len;
        for (int i = 0; i < kN; i += len) {
            for (int k = 0; k < half; ++k) {
                const Pair w = g_turns[k * jump], b = line[i + k + half];
                const Pair c(b.real() * w.real() - b.imag() * w.imag(), b.real() * w.imag() + b.imag() * w.real()), a = line[i + k];
                line[i + k] = a + c;
                line[i + k + half] = a - c;
            }
        }
    }
    for (int i = 0; i < kN; ++i) {
        v[(size_t)i * step] = line[i];
    }
}

// Two real pictures at a time: one in the real part, one in the other
void Transform(int which, double time) {
    Tile& tile = g_tiles[which / 2];
    static thread_local std::vector<Pair> v;
    v.assign(kN * kN, Pair(0.0f, 0.0f));
    const float step = 2.0f * kPi / kWide[which / 2];
    const Pair i1(0.0f, 1.0f);
    for (int b = 0; b < kN; ++b) {
        for (int a = 0; a < kN; ++a) {
            const int i = b * kN + a, o = ((kN - b) & (kN - 1)) * kN + ((kN - a) & (kN - 1));
            if (tile.high[i] <= 0.0f && tile.high[o] <= 0.0f) {
                continue;
            }
            const float turn = -(float)std::fmod(tile.beats[i] * time, 2.0 * 3.14159265358979), c = std::cos(turn), s = std::sin(turn);
            const Pair one = tile.seed[i] * tile.high[i], two = tile.seed[o] * tile.high[o];
            const Pair h = 0.5f * (Pair(one.real() * c - one.imag() * s, one.real() * s + one.imag() * c) + std::conj(Pair(two.real() * c - two.imag() * s, two.real() * s + two.imag() * c)));
            const float kx = step * (a < kN / 2 ? a : a - kN), kz = step * (b < kN / 2 ? b : b - kN);
            if ((which & 1) == 0) {
                v[i] = h + i1 * (i1 * kx * h);
            } else {
                v[i] = i1 * kz * h + i1 * (-(kx * kx + kz * kz) * h);
            }
        }
    }
    for (int b = 0; b < kN; ++b) {
        Line(&v[(size_t)b * kN], 1);
    }
    for (int a = 0; a < kN; ++a) {
        Line(&v[a], kN);
    }
    float* data = g_made[which / 2].data() + (which & 1) * 2;
    for (int i = 0; i < kN * kN; ++i) {
        data[i * 4] = v[i].real();
        data[i * 4 + 1] = v[i].imag();
    }
}

int Tiles() { return g_lake.sea ? 0 : 1; }  // (the first that is needed)

void MakeNow(bool at_once, float seconds) {
    if (g_now.empty()) {
        g_now.assign(kNow * kNow, vec4(0.0f, 0.0f, 0.0f, 0.0f));
        at_once = true;
    }
    // (as high as they are after so far a way, of what is in the picture)
    const int kWays = 24;
    float at[kWays][kTiles], full[kTiles];
    const float speed = std::max(0.35f, length(g_wind));
    for (int t = 0; t < kTiles; ++t) {
        full[t] = std::max(1e-6f, Tall(t, speed, g_far));
        for (int i = 0; i < kWays; ++i) {
            at[i][t] = std::min(1.0f, Tall(t, speed, std::pow(2.0f, i * 0.65f)) / full[t]);
        }
    }
    const float wide = kSide * g_lake.place / kNow, k = at_once ? 1.0f : 1.0f - std::exp(-seconds / 9.0f);
    for (int z = 0; z < kNow; ++z) {
        for (int x = 0; x < kNow; ++x) {
            const float wx = g_lake.from + (x + 0.5f) * wide, wz = g_lake.from + (z + 0.5f) * wide;
            const float far = std::max(1.0f, Fetch(wx, wz, g_wind)), row = std::min(kWays - 1.001f, std::log2(far) / 0.65f);
            const int i = (int)row;
            vec4& now = g_now[(size_t)z * kNow + x];
            for (int t = 0; t < kTiles; ++t) {
                float high = at[i][t] + (at[i + 1][t] - at[i][t]) * (row - i);
                if (g_lake.sea && t < 2) {
                    high = std::max(high, t == 0 ? 0.42f : 0.55f);  // (the swell bends round an island)
                }
                now[t] += (high - now[t]) * k;
            }
            now[3] = IceAbout(wx, wz);
        }
    }
    g_now_cold = Cold();
    Textures::Instance()->UpdatePart(g_now_map, 0, 0, kNow, kNow, &g_now[0][0]);
}

}  // namespace

void UpdateWaves(float seconds) {
    if (!g_lake.open) {
        return;
    }
    PROFILER_ZONE(g_profiler_ctx, "Water: the wind's waves");
    Textures* textures = Textures::Instance();
    const vec2 wind = Weather::Now().steady * 10.0f;
    const bool fresh = !g_begun;
    // (made by the others since the last frame: a frame behind, and the main thread never waits for them)
    if (g_making.Submitted()) {
        Jobs::Wait(g_making);
        g_ready = true;
    }
    const auto show = [&]() {
        g_ready = false;
        for (int t = Tiles(); t < kTiles; ++t) {
            g_tiles[t].data.swap(g_made[t]);
            textures->UpdatePart(g_tiles[t].map, 0, 0, kN, kN, g_tiles[t].data.data());
            textures->GenerateMipmap(g_tiles[t].map);
        }
    };
    if (g_ready && !fresh) {
        show();
    }
    if (fresh) {
        g_begun = true;
        if (g_turns.empty()) {
            Begin();
        }
        g_far = g_lake.sea ? 30000.0f : 20.0f;
        for (const std::vector<float>& f : g_lake.fetch) {
            for (float d : f) {
                g_far = std::max(g_far, d);
            }
        }
        for (int t = 0; t < kTiles; ++t) {
            Tile& tile = g_tiles[t];
            tile.map = textures->makeTexture(kN, kN, GL_RGBA32F, GL_RGBA, true);
            for (GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) {
                textures->SetSamplingParameter(tile.map, wrap, GL_REPEAT);
            }
            textures->SetSamplingParameter(tile.map, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            textures->SetSamplingParameter(tile.map, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            textures->SetTextureName(tile.map, "Water::Waves");
            std::fill(tile.data.begin(), tile.data.end(), 0.0f);
            textures->UpdatePart(tile.map, 0, 0, kN, kN, tile.data.data());
            textures->GenerateMipmap(tile.map);
        }
        g_now_map = textures->makeRectangularTexture(kNow, kNow, GL_RGBA32F, GL_RGBA);
        for (GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) {
            textures->SetSamplingParameter(g_now_map, wrap, GL_CLAMP_TO_EDGE);
        }
        textures->SetSamplingParameter(g_now_map, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        textures->SetSamplingParameter(g_now_map, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        textures->SetTextureName(g_now_map, "Water::Now");
    }
    if (fresh || length(wind - g_wind) > 0.05f + 0.04f * length(wind)) {
        Blow(wind, fresh);
    }
    g_next -= seconds;
    if (fresh || g_next <= 0.0f) {
        MakeNow(fresh, 0.25f);
        g_next = 0.25f;
    }
    textures->bindTexture(g_lake.map, TEX_WATER_MAP);
    textures->PinUnit(TEX_WATER_MAP, true);
    // (waves grow and die down slowly)
    const double time = game_timer.GetRenderTime();
    const float k = 1.0f - std::exp(-seconds / 7.0f);
    const int first = Tiles();
    if (seconds > 0.0f || fresh) {
        for (int t = first; t < kTiles; ++t) {
            Tile& tile = g_tiles[t];
            for (int i = 0; i < kN * kN; ++i) {
                tile.high[i] += (tile.high_to[i] - tile.high[i]) * k;
            }
            g_made[t].resize(kN * kN * 4);
        }
        g_making = Jobs::Dispatch((kTiles - first) * 2, 1, [first, time](int begin, int end) {
            for (int i = begin; i < end; ++i) {
                Transform(first * 2 + i, time);
            }
        });
        g_ready = !g_making.Submitted();  // (no room among the jobs: made at once)
        if (fresh) {
            Jobs::Wait(g_making);
            show();
        }
    }
}

void ClearWaves() {
    Jobs::Wait(g_making);
    g_ready = false;
    if (g_begun) {
        Textures::Instance()->PinUnit(TEX_WATER_MAP, false);
    }
    for (Tile& tile : g_tiles) {
        tile.map.clear();
    }
    g_now_map.clear();
    g_now.clear();
    g_begun = false;
    g_next = 0.0f;
    g_wind = vec2(1e9f, 0.0f);
}

vec3 Waves(float x, float z) {
    if (g_now.empty()) {
        return vec3(0.0f);
    }
    const float wide = kSide * g_lake.place / kNow;
    const float fx = std::max(0.0f, std::min(kNow - 1.001f, (x - g_lake.from) / wide - 0.5f)), fz = std::max(0.0f, std::min(kNow - 1.001f, (z - g_lake.from) / wide - 0.5f));
    const int cx = (int)fx, cz = (int)fz;
    vec3 sum(0.0f);
    for (int k = 0; k < 4; ++k) {
        const vec4& n = g_now[(size_t)(cz + (k >> 1)) * kNow + cx + (k & 1)];
        const float part = ((k & 1) ? fx - cx : 1.0f - (fx - cx)) * ((k >> 1) ? fz - cz : 1.0f - (fz - cz));
        sum += vec3(n[0], n[1], n[2]) * part;
    }
    return sum;
}

float Wave(float x, float z) {
    if (!g_begun || !g_lake.open) {
        return 0.0f;
    }
    const vec3 much = Waves(x, z);
    float sum = 0.0f;
    for (int t = Tiles(); t < 2; ++t) {
        const float fx = x / kWide[t] * kN - 0.5f, fz = z / kWide[t] * kN - 0.5f;
        const int cx = Down(fx), cz = Down(fz);
        for (int k = 0; k < 4; ++k) {
            const float part = ((k & 1) ? fx - cx : 1.0f - (fx - cx)) * ((k >> 1) ? fz - cz : 1.0f - (fz - cz));
            sum += part * much[t] * g_tiles[t].data[((size_t)((cz + (k >> 1)) & (kN - 1)) * kN + ((cx + (k & 1)) & (kN - 1))) * 4];
        }
    }
    return sum;
}

namespace {

// The fine mesh: `kHalf` squares to each side of the camera, wider and wider; the outermost first, so that a near wave covers a far one
const int kHalf = 150;
Model g_grid;

float Reach() { return g_lake.sea ? 420.0f : 64.0f; }

}  // namespace

Model* Grid() {
    if (!g_lake.open) {
        return NULL;
    }
    if (g_grid.vertices.empty()) {
        const int n = 2 * kHalf + 1;
        for (int z = 0; z < n; ++z) {
            for (int x = 0; x < n; ++x) {
                const float corner[3] = {(float)(x - kHalf) / kHalf, 0.0f, (float)(z - kHalf) / kHalf};
                g_grid.vertices.insert(g_grid.vertices.end(), corner, corner + 3);
                const float to_x[3] = {1.0f, 0.0f, 0.0f}, to_z[3] = {0.0f, 0.0f, 1.0f}, up[3] = {0.0f, 1.0f, 0.0f};
                g_grid.tangents.insert(g_grid.tangents.end(), to_x, to_x + 3);
                g_grid.bitangents.insert(g_grid.bitangents.end(), to_z, to_z + 3);
                g_grid.normals.insert(g_grid.normals.end(), up, up + 3);
                g_grid.tex_coords.push_back(0.0f);
                g_grid.tex_coords.push_back(0.0f);
            }
        }
        const auto square = [&](int x, int z) {
            const unsigned a = z * n + x, b = a + n;
            for (unsigned i : {a, b, a + 1, a + 1, b, b + 1}) {
                g_grid.faces.push_back(i);
            }
        };
        for (int ring = 0; ring < kHalf; ++ring) {
            const int lo = ring, hi = 2 * kHalf - 1 - ring;
            for (int i = lo; i <= hi; ++i) {
                square(i, lo);
                square(i, hi);
                if (i != lo && i != hi) {
                    square(lo, i);
                    square(hi, i);
                }
            }
        }
    }
    return &g_grid;
}

bool Fine(const EnvObject* object) {
    return g_begun && Sky::Natural() && object->ofr->shader_name.find("#WATER") != std::string::npos && object->ofr->shader_name.find("#BROOK") == std::string::npos && Grid() != NULL;
}

namespace {

Look g_look;
double g_look_time = -1.0;

struct Kind {
    vec3 takes, gives;
    float size, seconds;           // of the waves that come in, 1: the sea's
    float high, high_wind, most;   // metres, a metre a second of wind
    float runs, runs_wind;         // how high up the bank
    float mud;                     // how much rain washes into it
};
// (the order of Lake::Kind)
const Kind kKinds[] = {
    {vec3(0.42f, 0.135f, 0.205f), vec3(0.0100f, 0.0088f, 0.0096f), 0.24f, 2.3f, 0.010f, 0.0130f, 0.14f, 0.006f, 0.0075f, 0.10f},
    {vec3(0.55f, 0.300f, 0.460f), vec3(0.0110f, 0.0100f, 0.0080f), 0.13f, 1.7f, 0.003f, 0.0040f, 0.04f, 0.002f, 0.0025f, 0.25f},
    {vec3(0.52f, 0.260f, 0.360f), vec3(0.0170f, 0.0160f, 0.0125f), 0.15f, 1.6f, 0.000f, 0.0030f, 0.03f, 0.002f, 0.0015f, 1.00f},
    {vec3(0.80f, 1.350f, 2.500f), vec3(0.0120f, 0.0090f, 0.0045f), 0.13f, 1.7f, 0.002f, 0.0035f, 0.03f, 0.001f, 0.0020f, 0.20f},
    {vec3(0.37f, 0.078f, 0.062f), vec3(0.0034f, 0.0060f, 0.0078f), 1.00f, 6.4f, 0.300f, 0.0620f, 1.15f, 0.170f, 0.0230f, 0.00f},
};

}  // namespace

const Look& Looks() {
    const double time = game_timer.GetRenderTime();
    if (time == g_look_time) {
        return g_look;
    }
    const float past = g_look_time < 0.0 || time < g_look_time ? 1e3f : (float)(time - g_look_time);
    g_look_time = time;
    const Weather::Air& air = Weather::Now();
    const Kind& kind = kKinds[g_lake.kind];
    // (the wind raises them slowly, and they last)
    static float wind = 0.0f, mud = 0.0f;
    wind += (length(air.steady) * 10.0f - wind) * (1.0f - std::exp(-past / 9.0f));
    mud += (std::min(1.0f, 0.35f * air.puddles + 0.75f * air.rain) - mud) * (1.0f - std::exp(-past / 25.0f));
    const bool any = g_lake.open && g_begun;
    g_look.surf = vec4(any ? std::min(kind.most, kind.high + kind.high_wind * wind) : 0.0f, kind.size, (float)std::fmod(time / kind.seconds, 4096.0),
                       any ? kind.runs + kind.runs_wind * wind : 0.0f);
    const float in = mud * kind.mud;
    g_look.takes = vec4(kind.takes + vec3(0.9f, 1.2f, 1.7f) * in, 0.0f);
    g_look.gives = vec4(kind.gives + vec3(0.085f, 0.066f, 0.040f) * in, mud);
    return g_look;
}

namespace {

float Bank(float x, float z) {
    const float fx = std::max(0.0f, std::min(kSide - 1.001f, (x - g_lake.from) / g_lake.place - 0.5f)), fz = std::max(0.0f, std::min(kSide - 1.001f, (z - g_lake.from) / g_lake.place - 0.5f));
    const int cx = (int)fx, cz = (int)fz;
    const float px = fx - cx, pz = fz - cz;
    const float* row = &g_lake.shore[(size_t)cz * kSide + cx];
    return (row[0] * (1.0f - px) + row[1] * px) * (1.0f - pz) + (row[kSide] * (1.0f - px) + row[kSide + 1] * px) * pz;
}

float Size(float n, float qx, float qz) { return 0.44f + 0.28f * (0.5f + 0.5f * std::sin(n * 2.39f)) + 0.28f * (0.5f + 0.5f * std::sin(qx * 0.093f + qz * 0.084f + n * 1.9f)); }
float Tongues(float n, float qx, float qz) {
    return Size(n, qx, qz) * (1.0f + 0.17f * std::sin(qx * 0.83f + 1.3f * std::sin(qz * 0.61f + n) + n * 2.1f) + 0.14f * std::sin(qz * 1.07f + 1.1f * std::sin(qx * 0.9f - n) + n * 1.3f) + 0.07f * std::sin(qx * 2.3f - qz * 1.9f + n * 4.1f));
}

}  // namespace

float Comes(float x, float z) {
    const vec4 surf = Looks().surf;
    if (surf[0] <= 0.0f || !g_lake.open || g_lake.shore.empty()) {
        return 0.0f;
    }
    float shore = Bank(x, z);
    if (shore > 64.0f * surf[1] || shore < -10.0f) {
        return 0.0f;
    }
    const float e = 1.8f;
    shore = 0.36f * shore + 0.16f * (Bank(x + e, z) + Bank(x - e, z) + Bank(x, z + e) + Bank(x, z - e));
    const vec3 now = Waves(x, z);
    const float much = Cold() > 0.0f && Ice(x, z) > 0.004f ? 0.0f : g_lake.sea ? 0.6f + 0.4f * now[0] : now[1];
    const float s = std::max(0.0f, shore) / surf[1], qx = x / surf[1], qz = z / surf[1];
    const float bends = 0.05f * std::sin(qx * 0.061f + 2.1f * std::sin(qz * 0.037f)) + 0.05f * std::sin(qz * 0.071f + 1.7f * std::sin(qx * 0.043f));
    const float winds = s + Smooth(1.0f, 14.0f, s) * (0.9f * std::sin(qx * 0.13f + 1.2f * std::sin(qz * 0.09f)) + 0.7f * std::sin(qz * 0.17f - 1.1f * std::sin(qx * 0.11f)));
    const float p = std::log(1.0f + 0.0583f * winds) / 0.35f + surf[2] + bends, n = std::floor(p), at = p - n - 0.5f;
    const float where = s + 2.2f * std::sin(qx * 0.21f + qz * 0.17f + n * 3.1f);
    const float broken = Smooth(11.5f, 7.0f, where), leans = Smooth(20.0f, 9.0f, where);
    const float w = at < 0.0f ? 0.15f - 0.10f * leans : 0.15f + 0.06f * broken;
    const float high = surf[0] * much * Smooth(62.0f, 13.0f, s) * (0.18f + 0.82f * Smooth(0.0f, 8.5f, s)) * (Size(n, qx, qz) * std::exp(-at * at / (w * w)) - 0.145f);
    const float r = surf[2] + bends - 0.5f, m = std::floor(r), u = r - m;
    return high + surf[3] * much * Tongues(m, qx, qz) * Smooth(0.0f, 0.28f, u) * Smooth(1.0f, 0.34f, u) * Smooth(7.0f, 0.0f, s);
}

float Washes(float x, float z) {
    if (!g_lake.open || !g_begun) {
        return kNone;
    }
    const int px = (int)std::floor((x - g_lake.from) / g_lake.place), pz = (int)std::floor((z - g_lake.from) / g_lake.place);
    if (px < 0 || pz < 0 || px >= kSide || pz >= kSide || g_lake.level[(size_t)pz * kSide + px] <= kNone) {
        return kNone;
    }
    return g_lake.level[(size_t)pz * kSide + px] + std::max(0.0f, Comes(x, z));
}

float Still(float x, float z) {
    if (!g_lake.open) {
        return kNone;
    }
    const int px = (int)std::floor((x - g_lake.from) / g_lake.place), pz = (int)std::floor((z - g_lake.from) / g_lake.place);
    return px < 0 || pz < 0 || px >= kSide || pz >= kSide ? kNone : g_lake.level[(size_t)pz * kSide + px];
}

vec4 Shore(const vec3& eye) {
    if (!g_begun || !g_lake.open) {
        return vec4(0.0f, 0.0f, -1.0f, 0.0f);
    }
    Spot spot;
    const float under = At(eye[0], eye[2], &spot) && eye[1] > spot.level - spot.depth - 0.5f ? spot.level + Wave(eye[0], eye[2]) - eye[1] : 0.0f;
    return vec4(g_lake.from, 1.0f / (kSide * g_lake.place), 0.03f + 1.2f * g_tiles[1].tall + (g_lake.sea ? 0.8f * g_tiles[0].tall : 0.0f), std::max(0.0f, under));
}

void SetUniforms(Shaders* shaders, int part) {
    Textures* textures = Textures::Instance();
    const Weather::Air& air = Weather::Now();
    if (g_lake.open && g_begun) {
        textures->bindTexture(g_now_map, TEX_WATER_NOW);
        textures->bindTexture(g_tiles[1].map, TEX_WATER_WAVES);
        textures->bindTexture(g_tiles[2].map, TEX_WATER_WAVES + 1);
        textures->bindTexture(g_tiles[0].map, TEX_WATER_WAVES + 2);
    }
    const vec3 eye = ActiveCameras::Get()->GetPos();
    shaders->SetUniformVec4("water_by", Near());
    shaders->SetUniformVec4("water_comes", Looks().surf);
    const float snap = 0.5f, reach = Reach();
    shaders->SetUniformVec4("water_map", vec4(g_lake.from, 1.0f / (kSide * g_lake.place), g_lake.open && g_begun ? 1.0f : 0.0f, g_lake.sea ? g_lake.sea_level : kNone));
    shaders->SetUniformVec4("water_grid", vec4(std::floor(eye[0] / snap + 0.5f) * snap, std::floor(eye[2] / snap + 0.5f) * snap, reach, (float)part));
    shaders->SetUniformVec4("water_tiles", vec4(1.0f / kWide[1], 1.0f / kWide[2], 1.0f / kWide[0], g_lake.sea ? 1.0f : 0.0f));
    shaders->SetUniformVec4("water_steep", vec4(g_tiles[1].steep, g_tiles[2].steep, g_lake.sea ? g_tiles[0].steep : 0.0f, length(air.steady) * 10.0f));
    vec4 holes[16];
    const int count = Holes(holes);
    shaders->SetUniformFloat("water_ice_since", (Cold() - g_now_cold) * 0.42f);  // (ice.cpp, Thick: metres it has grown or lost since the map)
    shaders->SetUniformVec4("water_ice", vec4(Cold(), (float)count, air.deep, air.snow));
    for (int i = 0; i < count; ++i) {
        const std::string name = "water_holes[" + std::to_string(i) + "]";
        shaders->SetUniformVec4(name.c_str(), holes[i]);
    }
}

}  // namespace Water
