// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: snow that lies on a generated map. All of the land has it as a colour (weather_snow.glsl); about the camera it is a layer
// of its own, a fine mesh on the land (envobject #TERRAIN #SNOW_SHELL), which gives way under whatever is lower than its surface: feet, hands,
// bodies that slide, roll or lie. Past that a coarse one (#SNOW_FAR), as deep, goes on until one can't tell its thickness any more: with only
// the near one the snow was seen to grow out of the ground as one walked (user 12-23). What falls fills it again. Each player's own: only looks (everyone has the same characters, so the same
// tracks near them).
#pragma once

#include <Graphics/textureref.h>
#include <Math/vec3.h>
#include <Math/vec4.h>

#include <vector>

class SceneGraph;
class Falling;

class SnowGround {
   public:
    void Clear();
    // Once a frame, after Falling::Update (what stands over a place is known there)
    void Update(SceneGraph* scenegraph, const Falling& over, const vec3& eye, float seconds);
    bool Lies() const { return ready_ && deep_ > 0.0f; }
    // The mesh near by or the one far off, for a program made with #SNOW_SHELL (and #SNOW_FAR; its uniforms too)
    void DrawShell(int shader, bool wide) const;
    // How deep it lies at a place, metres, trodden or not (0: none, or too far off to know)
    float Deep(const vec3& at) const;
    // How high its surface is there as it lies untrodden (far below all: none, or too far off to know)
    float Lying(float x, float z) const;
    // How much lies at a place, trodden or not, from the coarse map: 0 .. 1
    float Much(float x, float z) const;
    // For the shaders (ClusterInfo's snow_now and snow_map; w of the first: how far it is winter, Air::look)
    vec4 Now() const;
    vec4 Map() const;
    // What was thrown up since the last frame: from where, which way
    struct Puff {
        vec3 at, way;
        float much;
        vec3 color = vec3(0.0f);  // (black: what is usual)
    };
    std::vector<Puff>& Thrown() { return thrown_; }

    // The land by itself, for the water too: its height (far below all: none there), and the same for `side` times `side` places, `place`
    // metres each, from `from` on
    void FindLand(SceneGraph* scenegraph);
    bool HasLand() const { return !corners_.empty(); }
    float Wide() const { return -land_from_; }
    float Land(float x, float z) const;
    void Lands(int side, float from, float place, float* to) const;
    // ... for `side` times `side` (at most 64, a power of two) places of a map of the world, from its place x, z on
    void LandOf(int x, int z, int side, float place, float* to) const;

    static const int kSide = 1024;    // places of the map across
    static constexpr float kPlace = 0.04f;  // metres each
    static constexpr float kDeepest = 0.17f;
    static const int kFarSide = 512;
    static constexpr float kFarPlace = 0.5f;

   private:
    struct Place {
        float pressed;  // 0 untouched .. 1 down to the ground; below 0: pushed up beside a track
        float land;     // the ground's height
        float gets;     // how much of the snow comes down here (roofs, crowns)
        float top;      // the highest solid thing's height
    };
    struct Part {
        int x, z, w, h;
    };
    Place& At(int x, int z) { return places_[(size_t)(z & (kSide - 1)) * kSide + (x & (kSide - 1))]; }
    const Place& At(int x, int z) const { return places_[(size_t)(z & (kSide - 1)) * kSide + (x & (kSide - 1))]; }
    // The land's height at each place of a part of a map
    void Heights(int x0, int z0, int x1, int z1, float place, Place* places, int side) const;
    void FarFill(int x0, int z0, int x1, int z1, const Falling& over);
    void FarFollow(const vec3& eye, const Falling& over);
    void Fill(int x0, int z0, int x1, int z1, const Falling& over, bool keep = false);
    void Again(const Falling& over);  // (places of the world, the last ones not included)
    void Follow(const vec3& eye, const Falling& over);
    void Settle(float seconds);
    void Tread(SceneGraph* scenegraph, const vec3& eye);
    void Press(const vec3& a, const vec3& b, float round, float low_a, float low_b, const vec3& way);
    void Send(TextureRef& map, const std::vector<Place>& places, std::vector<Part>& parts, int side, const char* name);
    void FindRoofs(SceneGraph* scenegraph, const vec3& eye);
    void Cover(int x0, int z0, int x1, int z1, float place, Place* places, int side, const Falling& over) const;

    struct Roof {
        float top = -10000.0f;  // (that: nothing solid over the land here)
        float gets = 1.0f;
    };
    std::vector<Roof> roof_;           // each metre of the land
    std::vector<vec3> fires_;          // burning ones: the snow about them has melted
    std::vector<int> roof_order_;      // those still to be looked at
    size_t roof_next_ = 0, roofs_of_ = 0;
    int roofs_ = 0, roof_state_ = 0, roof_shown_ = 0;  // (state: 0 not begun, 1 at it, 2 known)
    std::vector<Place> places_;
    std::vector<Part> parts_;          // changed since they were sent (places of the world)
    std::vector<float> corners_;       // the land's triangles, nine numbers each
    std::vector<std::vector<int>> near_;  // ... those over each square of it
    int squares_ = 0;
    float land_from_ = 0.0f;
    const void* land_of_ = nullptr;
    TextureRef map_;
    std::vector<Place> far_places_;
    std::vector<Part> far_parts_;
    TextureRef far_map_;
    int far_x_ = 0, far_z_ = 0;
    bool far_ready_ = false;
    bool only_ice_ = false;            // ... for the ice's sake: only where there is water
    bool coming_ = false;              // it begins to lie: its maps are being made
    int near_left_ = 0, near_row_ = 0, far_left_ = 0, far_row_ = 0;  // rows to make anew, and the next one
    int water_ = 0;                    // (Water::Found then)
    int ice_ = 0;                      // (Water::IceState then)
    size_t crowns_of_ = 0;             // Falling's, when the far map was made
    int x_ = 0, z_ = 0;                // the map's first place, of the world
    bool ready_ = false;
    float deep_ = 0.0f;                // 0 .. 1 of kDeepest
    float falls_ = 0.0f;
    int row_ = 0;
    double since_ = 0.0;               // seconds gone by, for Settle's rows
    std::vector<double> settled_;      // when each row was last seen to
    vec3 eye_;
    std::vector<Puff> thrown_;
};
