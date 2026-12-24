// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: sand one sinks into. What one stands on lies lower than what one sees (Sink: some ten centimetres where it is dry and
// deep, next to nothing by the water), so feet, hands and bodies go into it. About the camera a map holds how far it is pressed in; where it
// is, a fine mesh takes the land's place (envobject #TERRAIN #SAND_SHELL, and #SAND_CUT for the land). None of it is lost: what is dug out
// lies beside the hole, and dry sand slides back till it is no steeper than sand stands. Waves wash it smooth, wind and rain fill it.
#pragma once

#include <Graphics/textureref.h>
#include <Math/vec3.h>
#include <Math/vec4.h>

#include "snow.h"

#include <cstdint>
#include <unordered_map>
#include <vector>

class SceneGraph;
class TerrainObject;

class SandGround {
   public:
    void Clear();
    // Once a frame, after SnowGround::Update (the land's triangles are known there)
    void Update(SceneGraph* scenegraph, const SnowGround& ground, const vec3& eye, float seconds);
    // For the shaders (ClusterInfo's sand_map): the map's middle, 1 / its size, how far it goes (0: this land has no sand)
    vec4 Map() const;
    // Is any of it pressed in near the eye, and the mesh for it (a program made with #SAND_SHELL)
    bool Lies() const { return !shown_.empty(); }
    void DrawShell() const;
    // ... and for the land it takes the place of (#SAND_CUT)
    void SetCut() const;
    // Is what a foot throws up at that place ours
    bool Gives(const vec3& at) const;
    // What was thrown up since the last frame
    std::vector<SnowGround::Puff>& Thrown() { return thrown_; }

    static const int kMost = 64;  // tiles of the mesh drawn at once (envobject.vert, sand_tiles)

   private:
    static const int kTile = 32;                  // places of the map across one of its tiles
    static const int kTiles = 32;                 // ... of those across it
    static const int kSide = kTile * kTiles;
    static constexpr float kPlace = 0.03f;        // metres each
    static constexpr float kDeepest = 0.16f;  // ... pressed in at most
    struct Place {
        float deep = 0.0f;       // metres pressed in, below 0: pushed up
        float land = -10000.0f;  // (that: not asked yet)
    };
    struct Tile {
        bool trodden = false, changed = false;
        bool known = false;      // its places' land has been looked up
        float stands = 0.7f;     // how steep it stands before it slides (damp sand steeper)
        double seen = 0.0;       // when it was last worn down
        double slides = -1.0;    // till when it is looked whether it does
    };
    Place& At(int x, int z) { return places_[(size_t)(z & (kSide - 1)) * kSide + (x & (kSide - 1))]; }
    Tile& TileAt(int x, int z) { return tiles_[(size_t)(z & (kTiles - 1)) * kTiles + (x & (kTiles - 1))]; }  // (tiles of the world)
    void Follow(const SnowGround& ground, const vec3& eye);
    void Keep(int x, int z);
    void Wipe(int x, int z);
    bool Bring(int x, int z);
    bool Within(int x, int z) const { return x >= x_ && z >= z_ && x < x_ + kTiles && z < z_ + kTiles; }
    void Know(const SnowGround& ground, int x, int z);
    void Touch(const SnowGround& ground, int x, int z);
    void Slide(const SnowGround& ground, int x, int z);
    void Sink(TerrainObject* land);
    void Tread(SceneGraph* scenegraph, const SnowGround& ground, const vec3& eye);
    void Press(const SnowGround& ground, const vec3& a, const vec3& b, float round, float low_a, float low_b, const vec3& way, float soft);
    void Wear(int x, int z);
    void Send();

    // What was pressed in where the map no longer reaches (no more than kKept tiles: 8 KB each), the longest unseen forgotten first
    struct Left {
        Tile tile;
        std::vector<Place> places;
    };
    static const size_t kKept = 2048;
    std::unordered_map<uint64_t, Left> left_;

    std::vector<Place> places_;
    std::vector<Tile> tiles_;
    TextureRef map_;
    const void* land_of_ = nullptr;
    bool sand_ = false;
    int sunk_ = -1;              // (Water::Found when Sink was last done)
    std::vector<vec2> shown_;    // the tiles pressed in, where they begin
    std::vector<SnowGround::Puff> thrown_;
    int x_ = 0, z_ = 0;          // the map's first tile, of the world
    int next_ = 0;
    vec3 color_ = vec3(0.0f);    // (of the sand trodden just now)
    double now_ = 0.0;
};
