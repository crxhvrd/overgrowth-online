// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: where the water is. Read from the meshes of the map's water and from the land, once a level
#include "inside.h"

#include <Graphics/model.h>
#include <Graphics/models.h>
#include <Graphics/shaders.h>
#include <Graphics/sky.h>
#include <Graphics/textures.h>
#include <Internal/profiler.h>
#include <Internal/timer.h>
#include <Logging/logdata.h>
#include <Main/scenegraph.h>
#include <Math/mat4.h>
#include <Math/vec2math.h>
#include <Math/vec3math.h>
#include <Objects/envobject.h>
#include <Weather/air.h>
#include <Weather/snow.h>

#include <chrono>

extern Timer game_timer;

namespace Water {

Lake g_lake;

namespace {

const float kSquare = 4.0f;

struct Sheet {
    float c[9];
    vec2 flow;
    bool brook;
};
std::vector<Sheet> g_sheets;
std::vector<std::vector<int>> g_near;
std::vector<char> g_brooks;  // (is any of a square's a brook's?)
int g_squares = 0;
size_t g_count = 0;        // (how many things the level had when it was looked through)
bool g_looked = false;

size_t Index(int x, int z) { return (size_t)z * kSide + x; }

// f(x, z, the height there) for every place whose middle is in the triangle
template <typename F>
void Each(const float* c, float from, float place, int side, F f) {
    const float ux = c[3] - c[0], uz = c[5] - c[2], vx = c[6] - c[0], vz = c[8] - c[2], area = ux * vz - uz * vx;
    if (std::fabs(area) < 1e-8f) {
        return;
    }
    const int x0 = std::max(0, Down((std::min(c[0], std::min(c[3], c[6])) - from) / place - 0.5f)), x1 = std::min(side - 1, Down((std::max(c[0], std::max(c[3], c[6])) - from) / place + 0.5f));
    const int z0 = std::max(0, Down((std::min(c[2], std::min(c[5], c[8])) - from) / place - 0.5f)), z1 = std::min(side - 1, Down((std::max(c[2], std::max(c[5], c[8])) - from) / place + 0.5f));
    for (int z = z0; z <= z1; ++z) {
        for (int x = x0; x <= x1; ++x) {
            const float px = from + (x + 0.5f) * place - c[0], pz = from + (z + 0.5f) * place - c[2];
            const float u = (px * vz - pz * vx) / area, v = (ux * pz - uz * px) / area;
            if (u >= -1e-3f && v >= -1e-3f && u + v <= 1.001f) {
                f(x, z, c[1] + (c[4] - c[1]) * u + (c[7] - c[1]) * v);
            }
        }
    }
}

// The way a value given at a triangle's corners grows, over the ground
vec2 Slope(const float* c, float a, float b, float d) {
    const float ux = c[3] - c[0], uz = c[5] - c[2], vx = c[6] - c[0], vz = c[8] - c[2], area = ux * vz - uz * vx;
    if (std::fabs(area) < 1e-8f) {
        return vec2(0.0f);
    }
    const float p = b - a, q = d - a;
    return vec2((p * vz - q * uz) / area, (q * ux - p * vx) / area);
}

void Read(const EnvObject* eo, bool brook) {
    const Model& m = Models::Instance()->GetModel(eo->model_id_);
    const mat4 t = eo->GetTransform();
    for (size_t i = 0; i + 2 < m.faces.size(); i += 3) {
        Sheet s;
        float along[3] = {0.0f, 0.0f, 0.0f};
        for (int k = 0; k < 3; ++k) {
            const int f = m.faces[i + k];
            const vec3 at = t * vec3(m.vertices[f * 3], m.vertices[f * 3 + 1], m.vertices[f * 3 + 2]);
            s.c[k * 3] = at[0];
            s.c[k * 3 + 1] = at[1];
            s.c[k * 3 + 2] = at[2];
            if (brook && (size_t)f * 2 + 1 < m.tex_coords.size()) {
                along[k] = m.tex_coords[f * 2 + 1];  // (metres up along it)
            }
        }
        const float wide = std::max(std::fabs(s.c[0] - s.c[3]) + std::fabs(s.c[2] - s.c[5]), std::fabs(s.c[0] - s.c[6]) + std::fabs(s.c[2] - s.c[8]));
        if (wide > 200.0f) {  // (the sea outside the map)
            g_lake.sea = true;
            g_lake.sea_level = s.c[1];
            continue;
        }
        const vec2 rises = Slope(s.c, s.c[1], s.c[4], s.c[7]);
        const float fall = length(rises);
        if (brook) {
            // (as fast as its picture runs: envobject.frag, brook_speed)
            const vec2 up = Slope(s.c, along[0], along[1], along[2]);
            const float l = length(up);
            s.flow = l > 0.01f ? up * (-(0.35f + 2.1f * std::sqrt(std::min(fall, 1.2f))) / l) : vec2(0.0f);
        } else {
            s.flow = fall > 0.0004f ? rises * (-1.0f / fall) * std::sqrt(fall) : vec2(0.0f);  // (Manning's; the depth's part follows)
        }
        s.brook = brook;
        g_sheets.push_back(s);
    }
}

// How far from each place the nearest one is where `is` holds, and which one it is
void Far(const std::vector<char>& is, std::vector<float>* far, std::vector<int>* which) {
    far->assign((size_t)kSide * kSide, 1e6f);
    which->assign((size_t)kSide * kSide, -1);
    for (int i = 0; i < kSide * kSide; ++i) {
        if (is[i]) {
            (*far)[i] = 0.0f;
            (*which)[i] = i;
        }
    }
    const auto look = [&](int x, int z, int dx, int dz) {
        const int nx = x + dx, nz = z + dz;
        if (nx < 0 || nz < 0 || nx >= kSide || nz >= kSide) {
            return;
        }
        const int from = (*which)[Index(nx, nz)];
        if (from < 0) {
            return;
        }
        const float ox = (float)(from % kSide - x), oz = (float)(from / kSide - z), d = std::sqrt(ox * ox + oz * oz);
        if (d < (*far)[Index(x, z)]) {
            (*far)[Index(x, z)] = d;
            (*which)[Index(x, z)] = from;
        }
    };
    for (int z = 0; z < kSide; ++z) {
        for (int x = 0; x < kSide; ++x) {
            look(x, z, -1, 0);
            look(x, z, -1, -1);
            look(x, z, 0, -1);
            look(x, z, 1, -1);
        }
        for (int x = kSide - 1; x >= 0; --x) {
            look(x, z, 1, 0);
        }
    }
    for (int z = kSide - 1; z >= 0; --z) {
        for (int x = kSide - 1; x >= 0; --x) {
            look(x, z, 1, 0);
            look(x, z, 1, 1);
            look(x, z, 0, 1);
            look(x, z, -1, 1);
        }
        for (int x = 0; x < kSide; ++x) {
            look(x, z, -1, 0);
        }
    }
}

// How far each place is from the water's edge, metres (below 0: on land). The edge is where the ground really comes out of the water, between
// two places: counted from place to place it would be a stair, and the waves with it
void FindShore(const std::vector<char>& wet, const std::vector<float>& ground, std::vector<float>* shore) {
    const size_t all = (size_t)kSide * kSide;
    std::vector<vec2> edge(all, vec2(1e6f, 1e6f));
    std::vector<float> far(all, 1e12f);
    const auto offer = [&](int x, int z, const vec2& e) {
        const float ox = e[0] - x, oz = e[1] - z, d = ox * ox + oz * oz;
        const size_t i = Index(x, z);
        if (d < far[i]) {
            far[i] = d;
            edge[i] = e;
        }
    };
    for (int z = 0; z < kSide; ++z) {
        for (int x = 0; x < kSide; ++x) {
            for (int k = 0; k < 2; ++k) {
                const int nx = x + (k == 0), nz = z + (k == 1);
                if (nx >= kSide || nz >= kSide || wet[Index(x, z)] == wet[Index(nx, nz)]) {
                    continue;
                }
                const bool here = wet[Index(x, z)] != 0;
                const size_t w = here ? Index(x, z) : Index(nx, nz), d = here ? Index(nx, nz) : Index(x, z);
                const float under = std::max(0.0f, g_lake.depth[w]), over = ground[d] > kNone ? std::max(0.001f, ground[d] - g_lake.level[w]) : 1.0f;
                const float part = std::max(0.02f, std::min(0.98f, under / (under + over)));
                const vec2 e(x + (k == 0 ? (here ? part : 1.0f - part) : 0.0f), z + (k == 1 ? (here ? part : 1.0f - part) : 0.0f));
                offer(x, z, e);
                offer(nx, nz, e);
            }
        }
    }
    const auto look = [&](int x, int z, int dx, int dz) {
        const int nx = x + dx, nz = z + dz;
        if (nx >= 0 && nz >= 0 && nx < kSide && nz < kSide && far[Index(nx, nz)] < 1e11f) {
            offer(x, z, edge[Index(nx, nz)]);
        }
    };
    for (int z = 0; z < kSide; ++z) {
        for (int x = 0; x < kSide; ++x) {
            look(x, z, -1, 0);
            look(x, z, -1, -1);
            look(x, z, 0, -1);
            look(x, z, 1, -1);
        }
        for (int x = kSide - 1; x >= 0; --x) {
            look(x, z, 1, 0);
        }
    }
    for (int z = kSide - 1; z >= 0; --z) {
        for (int x = kSide - 1; x >= 0; --x) {
            look(x, z, 1, 0);
            look(x, z, 1, 1);
            look(x, z, 0, 1);
            look(x, z, -1, 1);
        }
        for (int x = 0; x < kSide; ++x) {
            look(x, z, -1, 0);
        }
    }
    std::vector<float> plain(all);
    for (size_t i = 0; i < all; ++i) {
        plain[i] = (wet[i] ? 1.0f : -1.0f) * std::min(600.0f, std::sqrt(far[i]) * g_lake.place);
    }
    // (its small corners rounded off)
    *shore = plain;
    for (int z = 1; z < kSide - 1; ++z) {
        for (int x = 1; x < kSide - 1; ++x) {
            const float* p = &plain[Index(x, z)];
            (*shore)[Index(x, z)] = 0.25f * p[0] + 0.125f * (p[-1] + p[1] + p[-kSide] + p[kSide]) + 0.0625f * (p[-kSide - 1] + p[-kSide + 1] + p[kSide - 1] + p[kSide + 1]);
        }
    }
}

const int kWays[8][2] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};

void FindFetch() {
    const int step = kSide / kFetch;
    std::vector<char> wet((size_t)kFetch * kFetch, 0);
    for (int z = 0; z < kFetch; ++z) {
        for (int x = 0; x < kFetch; ++x) {
            wet[(size_t)z * kFetch + x] = g_lake.depth[Index(x * step + step / 2, z * step + step / 2)] > 0.0f;
        }
    }
    const float out = g_lake.sea ? 30000.0f : 0.0f, metres = step * g_lake.place;
    for (int w = 0; w < 8; ++w) {
        std::vector<float>& f = g_lake.fetch[w];
        f.assign((size_t)kFetch * kFetch, 0.0f);
        const int dx = kWays[w][0], dz = kWays[w][1];
        const float each = metres * (dx != 0 && dz != 0 ? 1.4142f : 1.0f);
        for (int a = 0; a < kFetch; ++a) {
            const int z = dz > 0 ? kFetch - 1 - a : a;
            for (int b = 0; b < kFetch; ++b) {
                const int x = dx > 0 ? kFetch - 1 - b : b, nx = x + dx, nz = z + dz;
                if (wet[(size_t)z * kFetch + x]) {
                    const bool edge = nx < 0 || nz < 0 || nx >= kFetch || nz >= kFetch;
                    f[(size_t)z * kFetch + x] = each + (edge ? out : f[(size_t)nz * kFetch + nx]);
                }
            }
        }
    }
}

}  // namespace

bool FindLake(SceneGraph* scenegraph, const SnowGround& land) {
    const size_t count = scenegraph->visible_static_meshes_.size();
    if ((g_looked && g_count == count) || !land.HasLand()) {
        return false;
    }
    PROFILER_ZONE(g_profiler_ctx, "Water: where it is");
    const auto began = std::chrono::steady_clock::now();
    // (much is put down after a level has begun: only its water counts)
    static std::vector<const EnvObject*> had;
    std::vector<const EnvObject*> all;
    for (const EnvObject* eo : scenegraph->visible_static_meshes_) {
        if (eo->transparent && eo->ofr->shader_name.find("#WATER") != std::string::npos && eo->ofr->shader_name.find("#WATERFALL") == std::string::npos) {
            all.push_back(eo);
        }
    }
    g_count = count;
    if (g_looked && had == all) {
        return false;
    }
    had = all;
    g_looked = true;
    TextureRef map = g_lake.map;
    g_lake = Lake();
    g_lake.map = map;
    g_sheets.clear();
    g_near.clear();
    for (const EnvObject* eo : all) {
        Read(eo, eo->ofr->shader_name.find("#BROOK") != std::string::npos);
    }
    g_lake.any = !g_sheets.empty();
    if (!g_lake.any) {
        return true;
    }
    const float half = std::max(512.0f, land.Wide());
    g_lake.place = 2.0f * half / kSide;
    g_lake.from = -half;
    g_squares = (int)std::ceil(2.0f * half / kSquare);
    g_near.resize((size_t)g_squares * g_squares);
    g_brooks.assign(g_near.size(), 0);
    g_lake.level.assign((size_t)kSide * kSide, kNone);
    g_lake.depth.assign((size_t)kSide * kSide, kNone);
    g_lake.flow.assign((size_t)kSide * kSide, vec2(0.0f));
    for (size_t t = 0; t < g_sheets.size(); ++t) {
        const Sheet& s = g_sheets[t];
        const float* c = s.c;
        const int x0 = Down((std::min(c[0], std::min(c[3], c[6])) + half) / kSquare), x1 = Down((std::max(c[0], std::max(c[3], c[6])) + half) / kSquare);
        const int z0 = Down((std::min(c[2], std::min(c[5], c[8])) + half) / kSquare), z1 = Down((std::max(c[2], std::max(c[5], c[8])) + half) / kSquare);
        for (int z = std::max(0, z0); z <= std::min(g_squares - 1, z1); ++z) {
            for (int x = std::max(0, x0); x <= std::min(g_squares - 1, x1); ++x) {
                g_near[(size_t)z * g_squares + x].push_back((int)t);
                g_brooks[(size_t)z * g_squares + x] |= s.brook ? 1 : 0;
            }
        }
        if (!s.brook) {
            g_lake.open = true;
            Each(c, g_lake.from, g_lake.place, kSide, [&](int x, int z, float y) {
                g_lake.level[Index(x, z)] = std::max(g_lake.level[Index(x, z)], y);
                g_lake.flow[Index(x, z)] = s.flow;
            });
        }
    }
    if (!g_lake.open) {
        LOGI << "Water: brooks alone, " << g_sheets.size() << " triangles" << std::endl;
        return true;
    }
    std::vector<float> ground((size_t)kSide * kSide, kNone);
    land.Lands(kSide, g_lake.from, g_lake.place, ground.data());
    std::vector<char> wet((size_t)kSide * kSide, 0);
    size_t places = 0, run = 0;
    double deep = 0.0;
    for (int i = 0; i < kSide * kSide; ++i) {
        if (g_lake.level[i] > kNone) {
            // (no land under it: the sea's floor beyond the map)
            g_lake.depth[i] = ground[i] > kNone ? g_lake.level[i] - ground[i] : 20.0f;
            if (g_lake.depth[i] > 0.0f) {
                g_lake.flow[i] = g_lake.flow[i] * (11.0f * std::pow(std::min(g_lake.depth[i], 3.0f), 0.667f));
                const float l = length(g_lake.flow[i]);
                if (l > 1.3f) {
                    g_lake.flow[i] = g_lake.flow[i] * (1.3f / l);
                }
                run += l > 0.12f;
                deep += std::min(4.0f, g_lake.depth[i]);
            }
        }
        wet[i] = g_lake.depth[i] > 0.0f;
        places += wet[i];
    }
    const float area = places * g_lake.place * g_lake.place;
    g_lake.kind = g_lake.sea ? Lake::kSea : run * 3 > places ? Lake::kRiver : area < 3200.0f ? Lake::kPond : deep < 0.6 * places ? Lake::kFen : Lake::kLake;
    std::vector<float> to_wet;
    std::vector<int> b;
    Far(wet, &to_wet, &b);
    FindShore(wet, ground, &g_lake.shore);
    const std::vector<float> level = g_lake.level;
    for (int i = 0; i < kSide * kSide; ++i) {
        if (level[i] <= kNone && b[i] >= 0 && to_wet[i] < 11.0f) {
            g_lake.level[i] = level[b[i]];
        }
    }
    FindFetch();
    Textures* textures = Textures::Instance();
    if (!g_lake.map.valid()) {
        g_lake.map = textures->makeRectangularTexture(kSide, kSide, GL_RGBA32F, GL_RGBA);
        for (GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) {
            textures->SetSamplingParameter(g_lake.map, wrap, GL_CLAMP_TO_EDGE);
        }
        textures->SetSamplingParameter(g_lake.map, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        textures->SetSamplingParameter(g_lake.map, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        textures->SetTextureName(g_lake.map, "Water::Lake");
    }
    std::vector<float> data((size_t)kSide * kSide * 4);
    for (int i = 0; i < kSide * kSide; ++i) {
        data[i * 4] = level[i] > kNone ? level[i] : b[i] >= 0 ? level[b[i]] : g_lake.sea_level;
        data[i * 4 + 1] = g_lake.shore[i];
        data[i * 4 + 2] = g_lake.flow[i][0];
        data[i * 4 + 3] = g_lake.flow[i][1];
    }
    textures->UpdatePart(g_lake.map, 0, 0, kSide, kSide, data.data());
    LOGI << "Water: " << places << " places of open water, kind " << g_lake.kind << ", " << g_sheets.size() << " triangles, " << (g_lake.sea ? "the sea, " : "")
         << std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - began).count() << " ms" << std::endl;
    return true;
}

void ClearLake() {
    g_lake = Lake();
    g_sheets.clear();
    g_near.clear();
    g_count = 0;
    g_looked = false;
}

float Surface(float x, float z, vec2* flow, bool* brook) {
    if (!g_lake.any) {
        return kNone;
    }
    const int sx = Down((x - g_lake.from) / kSquare), sz = Down((z - g_lake.from) / kSquare);
    if (sx < 0 || sz < 0 || sx >= g_squares || sz >= g_squares) {
        return g_lake.sea ? g_lake.sea_level : kNone;
    }
    float best = kNone;
    for (int t : g_near[(size_t)sz * g_squares + sx]) {
        const Sheet& s = g_sheets[t];
        const float* c = s.c;
        const float ux = c[3] - c[0], uz = c[5] - c[2], vx = c[6] - c[0], vz = c[8] - c[2], area = ux * vz - uz * vx;
        if (std::fabs(area) < 1e-8f) {
            continue;
        }
        const float px = x - c[0], pz = z - c[2], u = (px * vz - pz * vx) / area, v = (ux * pz - uz * px) / area;
        if (u < -1e-3f || v < -1e-3f || u + v > 1.001f) {
            continue;
        }
        const float y = c[1] + (c[4] - c[1]) * u + (c[7] - c[1]) * v;
        if (y > best) {
            best = y;
            if (flow != NULL) {
                *flow = s.flow;
            }
            if (brook != NULL) {
                *brook = s.brook;
            }
        }
    }
    return best;
}

bool Any() { return g_lake.any; }

namespace {
const SnowGround* g_land = NULL;
int g_found = 0;
}

bool At(float x, float z, Spot* spot) {
    if (!g_lake.any || g_land == NULL) {
        return false;
    }
    Spot s;
    s.level = Surface(x, z, &s.flow, &s.brook);
    if (s.level <= kNone) {
        return false;
    }
    const float land = g_land->Land(x, z);
    s.depth = land > kNone ? s.level - land : 20.0f;
    if (s.depth <= 0.0f) {
        return false;
    }
    s.shore = s.brook ? 1.0f : 600.0f;
    if (!s.brook && g_lake.open) {
        const int px = Down((x - g_lake.from) / g_lake.place), pz = Down((z - g_lake.from) / g_lake.place);
        if (px >= 0 && pz >= 0 && px < kSide && pz < kSide) {
            s.shore = std::max(0.0f, g_lake.shore[Index(px, pz)]);
            s.flow = g_lake.flow[Index(px, pz)];
        }
    }
    if (spot != NULL) {
        *spot = s;
    }
    return true;
}

int Found() { return g_found; }

vec2 ToShore(float x, float z) {
    if (!g_lake.open) {
        return vec2(0.0f);
    }
    // (over some metres: past the small bays)
    for (int reach : {3, 8, 20}) {
        const int px = Down((x - g_lake.from) / g_lake.place), pz = Down((z - g_lake.from) / g_lake.place);
        if (px < reach || pz < reach || px >= kSide - reach || pz >= kSide - reach) {
            return vec2(0.0f);
        }
        const vec2 way(g_lake.shore[Index(px - reach, pz)] - g_lake.shore[Index(px + reach, pz)], g_lake.shore[Index(px, pz - reach)] - g_lake.shore[Index(px, pz + reach)]);
        const float l = length(way);
        if (l > 0.5f * reach) {
            return way / l;
        }
    }
    return vec2(0.0f);
}

float Fetch(float x, float z, const vec2& wind) {
    if (!g_lake.open) {
        return 0.0f;
    }
    const int step = kSide / kFetch;
    const int px = Down((x - g_lake.from) / (g_lake.place * step)), pz = Down((z - g_lake.from) / (g_lake.place * step));
    if (px < 0 || pz < 0 || px >= kFetch || pz >= kFetch) {
        return g_lake.sea ? 30000.0f : 0.0f;
    }
    // (toward where it comes from, and from the sides of that: a wave grows on all of it)
    const size_t i = (size_t)pz * kFetch + px;
    float turn = std::atan2(-wind[1], -wind[0]) / 0.7853982f;
    turn = turn < 0.0f ? turn + 8.0f : turn;
    const int a = (int)turn & 7, b = (a + 1) & 7;
    const float part = turn - std::floor(turn);
    const float ahead = g_lake.fetch[a][i] * (1.0f - part) + g_lake.fetch[b][i] * part;
    const float sides = g_lake.fetch[(a + 7) & 7][i] * (1.0f - part) + g_lake.fetch[a][i] * part + g_lake.fetch[b][i] * (1.0f - part) + g_lake.fetch[(b + 1) & 7][i] * part;
    return 0.6f * ahead + 0.2f * sides;
}

float Top(float x, float z, float ground) {
    if (!g_lake.any) {
        return ground;
    }
    const float level = Surface(x, z, NULL, NULL);
    return level > ground && level < ground + 60.0f ? level : ground;
}

float Brook(float x, float z) {
    if (!g_lake.any) {
        return kNone;
    }
    const int sx = Down((x - g_lake.from) / kSquare), sz = Down((z - g_lake.from) / kSquare);
    if (sx < 0 || sz < 0 || sx >= g_squares || sz >= g_squares || !g_brooks[(size_t)sz * g_squares + sx]) {
        return kNone;
    }
    bool brook = false;
    const float level = Surface(x, z, NULL, &brook);
    return brook ? level : kNone;
}

bool Under(float x, float z, float ground, float* top) {
    if (!g_lake.open) {
        return false;
    }
    const int px = Down((x - g_lake.from) / g_lake.place), pz = Down((z - g_lake.from) / g_lake.place);
    if (px < 0 || pz < 0 || px >= kSide || pz >= kSide || g_lake.level[Index(px, pz)] < ground + 0.01f) {
        return false;
    }
    *top = IceTop(x, z);
    return true;
}

void Update(SceneGraph* scenegraph, Falling& falling, const vec3& eye) {
    if (!Sky::Natural()) {
        return;
    }
    static double before = 0.0;
    const double time = game_timer.GetRenderTime();
    const float seconds = std::max(0.0f, std::min(0.1f, (float)(time - before)));
    before = time;
    PROFILER_ZONE(g_profiler_ctx, "Water");
    SnowGround& land = scenegraph->sky->snow;
    land.FindLand(scenegraph);
    g_land = &land;
    if (FindLake(scenegraph, land)) {
        ClearWaves();
        ClearIce();
        ClearNear();
        ++g_found;
    }
    if (g_lake.any) {
        UpdateIce(scenegraph, eye, seconds);
        UpdateWaves(seconds);
    }
    UpdateNear(scenegraph, land, falling, eye, seconds);
}

void Clear() {
    ClearNear();
    ClearIce();
    ClearWaves();
    ClearLake();
    g_land = NULL;
}

}  // namespace Water
