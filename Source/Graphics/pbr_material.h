// Overgrowth Online: what a surface is made of, for physically based light (Data/GLSL/pbr.glsl, envobject #PBR)
#pragma once
#include <Math/vec4.h>

#include <string>

// The level's shaders have #PBR (its "Custom Shader"): materials are wanted. Set with the global shader suffix
extern bool g_pbr_level;

// Roughness, metalness, reflectance by the sound material an object or a layer names (Data/Materials/wood.xml...); w 0: no map
vec4 PbrFromMaterial(const std::string& material_path);
// The map beside a colour map, "<colour map>_pbr.png" (red occlusion, green roughness, blue metalness), "" if there is none
std::string PbrMapFor(const std::string& color_map);
