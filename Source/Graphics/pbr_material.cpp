#include "pbr_material.h"

#include <Internal/filesystem.h>

#include <cstring>

bool g_pbr_level = false;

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
