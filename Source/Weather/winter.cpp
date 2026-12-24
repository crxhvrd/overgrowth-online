// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
#include "winter.h"
#include "air.h"
#include "season.h"
#include "snow.h"

#include <Asset/Asset/texture.h>
#include <Internal/profiler.h>
#include <Main/engine.h>
#include <Main/scenegraph.h>
#include <Objects/envobject.h>

#include <algorithm>
#include <cmath>

namespace {

struct Pair {
    const char *leafy, *bare;
};
const std::string kTrees = "Data/Textures/Plants/Trees/temperate/";
const Pair kPairs[] = {{"green_bush_c_alpha.tga", "winter_bush_c.tga"}, {"thick_bush_c_alpha.tga", "winter_bush_c.tga"}, {"deciduous_tree_c.tga", "deciduous_tree_winter_c.tga"}};
const int kPairCount = 3;
const float kBare = 0.98f;        // (Season::bare: from here on they wear the bare picture)

TextureAssetRef g_pictures[kPairCount][2];
size_t g_dressed = 0;             // how many things the scene had when they were last seen to
bool g_bare = false;
bool g_loaded = false;            // both pictures of each kind the level has: with the level, not in the frame the season changes

int PairOf(const std::string& color_map) {
    if (color_map.compare(0, kTrees.size(), kTrees) == 0) {
        for (int i = 0; i < kPairCount; ++i) {
            if (color_map.compare(kTrees.size(), std::string::npos, kPairs[i].leafy) == 0) {
                return i;
            }
        }
    }
    return -1;
}

float Smooth(float from, float to, float x) {
    x = std::max(0.0f, std::min(1.0f, (x - from) / (to - from)));
    return x * x * (3.0f - 2.0f * x);
}

}  // namespace

namespace Weather {

void DressTrees(SceneGraph* scenegraph) {
    const std::vector<EnvObject*>& all = scenegraph->visible_static_meshes_;
    const bool bare = Year().bare >= kBare;
    if (!g_loaded && !all.empty()) {
        g_loaded = true;
        for (const EnvObject* eo : all) {
            const int i = PairOf(eo->ofr->color_map);
            if (i < 0 || g_pictures[i][0].valid()) {
                continue;
            }
            for (int k = 0; k < 2; ++k) {
                g_pictures[i][k] = Engine::Instance()->GetAssetManager()->LoadSync<TextureAsset>(kTrees + (k == 1 ? kPairs[i].bare : kPairs[i].leafy), PX_SRGB, 0x0);
            }
        }
    }
    if (bare == g_bare && (!bare || g_dressed == all.size())) {
        return;
    }
    PROFILER_ZONE(g_profiler_ctx, "Trees for the season");
    for (EnvObject* eo : all) {
        const int i = eo->ofr->shader_name.find("#PLANT") == std::string::npos && !eo->plant_component_ ? -1 : PairOf(eo->ofr->color_map);
        if (i < 0 || eo->texture_ref_.empty()) {
            continue;
        }
        TextureAssetRef& picture = g_pictures[i][bare ? 1 : 0];
        if (!picture.valid()) {
            picture = Engine::Instance()->GetAssetManager()->LoadSync<TextureAsset>(kTrees + (bare ? kPairs[i].bare : kPairs[i].leafy), PX_SRGB, 0x0);
        }
        if (picture.valid()) {
            eo->texture_ref_[0] = picture;
        }
    }
    g_bare = bare;
    g_dressed = all.size();
}

void ClearWinter() {
    for (auto& pair : g_pictures) {
        pair[0] = pair[1] = TextureAssetRef();
    }
    g_dressed = 0;
    g_bare = g_loaded = false;
}

vec4 WinterLeaf(const std::string& color_map) {
    const vec4 none(0.0f, 0.0f, 0.0f, 0.0f);
    const Season& s = Year();
    if (s.bare <= 0.0f && s.turned <= 0.0f && s.fresh <= 0.0f && s.dry <= 0.0f) {
        return none;
    }
    if (PairOf(color_map) >= 0) {
        return g_bare ? vec4(2.0f, 1.0f, 0.0f, 0.0f) : vec4(std::min(1.0f, s.bare / kBare), s.turned, std::max(s.fresh, 0.001f), 0.0f);
    }
    for (const char* green : {"evergreen", "pine", "cypress", "fir_", "winter", "dead", "snowy"}) {
        if (color_map.find(green) != std::string::npos) {
            return none;
        }
    }
    return vec4(0.60f * s.bare, s.turned, std::max(s.fresh, 0.001f), 0.0f);  // (never all zeros: the end of summer dulls them too)
}

float BladeLeft(const SnowGround& snow, float x, float z, float stands) {
    const float look = Now().look, left = 1.0f - Smooth(0.20f, 0.62f, snow.Much(x, z));
    if (left <= 0.0f || (look > 0.0f && Noise(std::floor(x * 7.0f), std::floor(z * 7.0f)) < 0.35f * look)) {
        return 0.0f;
    }
    const float comes = stands < 1.0f ? std::max(0.0f, std::min(1.0f, (stands - Noise(std::floor(x * 11.0f), std::floor(z * 11.0f))) * 6.0f)) : 1.0f;
    return left * comes * (1.0f - 0.25f * look);
}

}  // namespace Weather
