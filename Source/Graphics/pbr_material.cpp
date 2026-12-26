#include "pbr_material.h"

#include <Asset/Asset/averagecolorasset.h>
#include <Asset/Asset/texture.h>
#include <Graphics/shaders.h>
#include <Graphics/textures.h>
#include <Internal/filesystem.h>
#include <Main/engine.h>

#include <cmath>
#include <cstdlib>
#include <cstring>

bool g_pbr_level = false;
bool g_natural_level = false;

vec4 PbrFromMaterial(const std::string& material_path) {
    static const struct {
        const char* name;
        float roughness, metalness, reflectance;
    } kKnown[] = {
        // (dust, earth and dead leaves are full of holes: light that goes in reflects less)
        {"cloth_fabric", 0.90f, 0.0f, 0.030f},
        {"cloth_leather", 0.60f, 0.0f, 0.040f},
        {"dirtyrock", 0.90f, 0.0f, 0.030f},
        {"dirt", 0.96f, 0.0f, 0.018f},
        {"drygrass", 0.85f, 0.0f, 0.025f},
        {"grass", 0.82f, 0.0f, 0.025f},
        {"gravel", 0.90f, 0.0f, 0.025f},
        {"ice", 0.12f, 0.0f, 0.020f},
        {"rocks", 0.78f, 0.0f, 0.040f},
        {"rock", 0.78f, 0.0f, 0.040f},
        {"sand", 0.93f, 0.0f, 0.022f},
        {"snow", 0.80f, 0.0f, 0.020f},
        {"wood", 0.80f, 0.0f, 0.035f},
    };
    const size_t slash = material_path.find_last_of("/\\");
    const std::string name = slash == std::string::npos ? material_path : material_path.substr(slash + 1);
    for (const auto& k : kKnown) {
        if (name.compare(0, std::strlen(k.name), k.name) == 0) {
            return vec4(k.roughness, k.metalness, k.reflectance, 0.0f);
        }
    }
    return vec4(0.80f, 0.0f, 0.035f, 0.0f);
}

std::string PbrMapFor(const std::string& color_map) {
    if (color_map.empty()) {
        return "";
    }
    const std::string map = color_map + "_pbr.png";
    for (const char* ending : {"", "_converted.dds"}) {
        if (FileExists(map + ending, kDataPaths | kModPaths | kWriteDir | kModWriteDirs)) {
            return map;
        }
    }
    return "";
}

float GroundTilesFor(const std::string& color_map) {
    const size_t end = color_map.rfind("cm_c.");
    size_t start = end;
    while (start != std::string::npos && start > 0 && color_map[start - 1] >= '0' && color_map[start - 1] <= '9') {
        --start;
    }
    if (end == std::string::npos || start == end) {
        return 1.0f;
    }
    const float cm = (float)std::atoi(color_map.substr(start, end - start).c_str());
    return cm > 0.0f ? 100.0f / (0.19f * cm) : 1.0f;
}

bool IsRock(const std::string& object_path) {
    return object_path.find("Environment/Rocks/") != std::string::npos || object_path.find("Environment/Cliffs/") != std::string::npos;
}

static TextureRef rock_scan[3];
static vec4 rock_scan_color;

static void LoadRockScan() {
    if (rock_scan[0].valid()) {
        return;
    }
    const std::string path = "Data/Textures/OvergrowthOnline/ground/rock_540cm_";
    AssetManager* assets = Engine::Instance()->GetAssetManager();
    Textures::Instance()->setWrap(GL_REPEAT);
    rock_scan[0] = assets->LoadSync<TextureAsset>(path + "c.png", PX_SRGB, 0x0)->GetTextureRef();
    rock_scan[1] = assets->LoadSync<TextureAsset>(path + "n.png")->GetTextureRef();
    rock_scan[2] = assets->LoadSync<TextureAsset>(path + "c.png_pbr.png")->GetTextureRef();
    const vec4 color = assets->LoadSync<AverageColor>(path + "c.png")->color();
    for (int i = 0; i < 3; ++i) {
        rock_scan_color[i] = std::pow(color[i], 2.2f);
    }
}

void BindRockScan() {
    LoadRockScan();
    for (int i = 0; i < 3; ++i) {
        Textures::Instance()->bindTexture(rock_scan[i], TEX_ROCK + i);
    }
    Shaders::Instance()->SetUniformVec4("rock_scan", rock_scan_color);
}

unsigned int RockScanColor() {
    LoadRockScan();
    return Textures::Instance()->returnTexture(rock_scan[0]);
}
