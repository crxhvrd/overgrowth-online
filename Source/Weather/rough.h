// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the ground's finer relief about the camera (user 12-24): lumps of soil and roots in a wood, clods on trodden earth,
// tussocks in turf, soft hollows in sand; some centimetres, all of it above the land (what the rays, bodies and shadows know stays under
// it). A map holds the land's height, how much stands on it there and its slope; a fine mesh is drawn by it over the land (envobject
// #TERRAIN #ROUGH_SHELL). Feet, bodies and things that lie there press it flat. What is broader is the land's own (MapGen/land_uneven.cpp).
#pragma once

#include <Graphics/textureref.h>
#include <Math/vec3.h>
#include <Math/vec4.h>

#include <vector>

class Camera;
class SceneGraph;
class SnowGround;
class TerrainObject;

class RoughGround {
   public:
    void Clear();
    // Once a frame, after SnowGround::Update (the land's triangles are known there)
    void Update(SceneGraph* scenegraph, const SnowGround& ground, const vec3& eye, float seconds);
    // For the shaders (weather_rough.glsl): how much of it stands out of the snow, -, 1 / the map's size, how far from the eye it is seen (0: none here)
    vec4 Map() const;
    bool Lies() const { return ready_; }
    // The mesh near by or the coarser one round it, for the program in use (made with #ROUGH_SHELL)
    void DrawShell(const Camera* camera, bool distant) const;

   private:
    static const int kTile = 32;             // places across one of its tiles
    static const int kTiles = 32;            // ... of those across the map
    static const int kSide = kTile * kTiles;
    static constexpr float kPlace = 0.05f;   // metres each
    struct Place {
        float land, high, flat;  // the land's height; what stands on it, metres; how far that is pressed flat, 0 .. 1
    };
    struct Tile {
        bool known = false, changed = false;
    };
    Place& At(int x, int z) { return places_[(size_t)(z & (kSide - 1)) * kSide + (x & (kSide - 1))]; }
    const Place& At(int x, int z) const { return places_[(size_t)(z & (kSide - 1)) * kSide + (x & (kSide - 1))]; }
    Tile& TileAt(int x, int z) { return tiles_[(size_t)(z & (kTiles - 1)) * kTiles + (x & (kTiles - 1))]; }
    void Know(const SnowGround& ground, int x, int z);
    void Press(const vec3& a, const vec3& b, float round, float low, float much);
    void Tread(SceneGraph* scenegraph, const vec3& eye);
    void Send();

    std::vector<Place> places_;
    std::vector<Tile> tiles_;
    TextureRef map_;
    const TerrainObject* land_of_ = nullptr;
    int x_ = 0, z_ = 0;  // the map's first tile
    bool ready_ = false, any_ = false;
    vec3 eye_;
};
