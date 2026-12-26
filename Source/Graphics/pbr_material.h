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
// How often a ground's picture lies on the way the game's own does once (envobject.frag #NATURAL: 5.3 m): those that say how much
// ground they show ("..._230cm_c.png", Tools/materials/make_ground.py) at their true size; 1 for all others
float GroundTilesFor(const std::string& color_map);

// Rocks and cliffs, by the object's file: #ROCK (Data/GLSL/rock_scan.glsl: on our own maps they are laid with a scan of a rock face)
bool IsRock(const std::string& object_path);
// For the program in use: that scan. Its colour picture's texture, for the rays
void BindRockScan();
unsigned int RockScanColor();
// The level's shaders have #NATURAL. Set as g_pbr_level is
extern bool g_natural_level;
