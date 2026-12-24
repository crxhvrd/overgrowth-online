// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: what falls through the air of a generated map: rain that keeps to the open sky (roofs, rocks and trees keep it off),
// its splashes where it lands, and leaves the wind takes off the broadleaved trees, which come down, lie there and blow on. Each player's
// own: only looks.
#pragma once

#include <Math/quaternions.h>
#include <Math/vec3.h>
#include <Weather/snow.h>

#include <vector>

class Camera;
class SceneGraph;
class TextureRef;

class Falling {
   public:
    void Clear();
    // Once a frame, after Weather::Update
    void Update(SceneGraph* scenegraph, const vec3& eye, float seconds);
    // Among the opaque things, with their motion for what puts frames together
    void DrawLeaves(SceneGraph* scenegraph, Camera* camera);
    // Snow that somebody's feet threw up
    enum Stuff { kSnow, kSand, kMud };
    void Throw(const std::vector<SnowGround::Puff>& puffs, Stuff stuff = kSnow);
    // A drop bursts on somebody, and one falls off him to the ground (`least`: no lower than that)
    void Burst(const vec3& at, float size);
    void Drip(const vec3& at, float least);
    // Water thrown up, back to `level`
    void Spray(const vec3& at, const vec3& way, float level);
    // What stands over a place of the grid: how high the highest solid thing is, how much the crowns keep off. False: not known
    bool Over(int x, int z, float* solid, float* keeps) const;
    static float CellSize();
    // The trees' crowns, all of the level's: f(middle, half of its size, does it stand bare in winter)
    template <class F>
    void EachCrown(F f) const {
        for (const Crown& c : crowns_) {
            f(c.middle, c.half, c.sheds);
        }
    }
    size_t Crowns() const { return crowns_.size(); }
    // Over all of them
    void DrawRain(SceneGraph* scenegraph, Camera* camera);

   private:
    // What stands over each place about the eye: a grid that goes with it, a place always in the same cell
    struct Rest {  // a leaf on the ground
        vec3 at, color;
        quaternion turn;
        float size, curl, luck;
    };
    struct Afloat {  // ... and one on open water
        Rest leaf;
        vec3 was, way = vec3(0.0f), out = vec3(0.0f, 1.0f, 0.0f);  // (`out`: the way the water lies under it)
        float level, look_next = 0.0f, spin = 0.0f, sun = 1.0f;
        vec2 flow = vec2(0.0f);
        bool aground = false;
    };
    struct Cell {
        int x = 1 << 30, z = 1 << 30;
        float ground = -10000.0f;  // the highest solid thing
        bool water = false;        // ... that is water
        float crown = -10000.0f;   // the top of the crowns over it ...
        float keeps = 0.0f;        // ... and how much of the rain they keep off
        vec3 up = vec3(0.0f, 1.0f, 0.0f);  // the ground's normal
        float sun = 1.0f;          // how much of the sun comes through the crowns
        std::vector<Rest> rest;    // the leaves that lie there
        bool afloat = false;       // ... they were let go on its water (`afloat_`)
        float fallen = 0.0f;       // ... as many as did then (Weather::Season::fallen)
    };
    struct Crown {
        vec3 middle, half;
        bool sheds;
        vec3 color;
    };
    struct Drop {
        vec3 at;
        float speed, luck;
    };
    struct Bit {  // of snow, sand or mud, thrown up
        vec3 at, way, color;
        float size, age, stays, ground, sun;
        bool dust, grain;
    };
    struct Splash {
        vec3 at;
        float age, size;
    };
    struct Leaf {
        vec3 at, was, way, color;
        quaternion turn;
        vec3 axis;
        float spin, phase, size, curl, ground, sun, sun_to, look_next, age;
        bool lies;
        vec3 glide = vec3(0.0f);   // how it sails just now, until it tips over
        float light = 1.0f;        // how easily the air takes it along
        float tips_next = 0.0f, spins = 0.0f;
    };

    struct Butterfly {
        vec3 at, was, color;
        vec3 way = vec3(0.0f), to = vec3(0.0f);
        float size = 0.02f, phase = 0.0f, heading = 0.0f, high = 0.0f, sun = 1.0f, turn_next = 0.0f, leaves = 0.0f;
    };

    static const int kAcross = 64;
    Cell& At(float x, float z);
    void Look(SceneGraph* scenegraph, const vec3& eye);
    void FindCrowns(SceneGraph* scenegraph);
    void Rain(const vec3& eye, float seconds);
    void Snow(const vec3& eye, float seconds);
    void DrawSnow(SceneGraph* scenegraph, Camera* camera, float pixel);
    void Leaves(SceneGraph* scenegraph, const vec3& eye, float seconds);
    void Shed(SceneGraph* scenegraph, const Crown& c);
    // Leaves on the ground: under the trees from the start (the same for everyone), stirred up by who runs through them
    // and by the gusts, and lying where they come down again
    struct Runner {
        vec3 foot, way;
        float speed, fell;
    };
    void Litter(Cell& cell);
    void FindRunners(SceneGraph* scenegraph, const vec3& eye);
    void Stir(float seconds);
    void Lift(Cell& cell, size_t which, const vec3& way);
    void Blow(const vec3& eye, float seconds);  // what the gusts and the whirls take along
    void Gather(const vec3& eye);
    void Float(const vec3& eye, float seconds);  // on waves, on a current, in somebody's wake
    float Ground(const Cell& cell, float x, float z) const;
    quaternion Flat(const vec3& up);
    vec3 Paint(const vec3& tree, float x, float z);
    void Motes(const SceneGraph* scenegraph, const vec3& eye, float seconds);
    void Butterflies(const vec3& eye, const vec3& sun, float seconds);
    float Shade(const vec3& at, const vec3& sun) const;
    bool Known(const Cell& cell, float x, float z) const;
    float Pick(float from, float to);

    std::vector<Cell> cells_;
    int look_ = 0;
    std::vector<Crown> crowns_;
    std::vector<int> near_;  // of crowns_
    size_t crowns_of_ = 0;   // how many things the level had then
    float near_next_ = 0.0f;
    std::vector<Drop> drops_;
    std::vector<Splash> splashes_;
    struct Falls {
        vec3 at;
        float speed, ground;
    };
    std::vector<Falls> drips_;
    struct Flies {
        vec3 at, way;
        float level, size;
    };
    std::vector<Flies> spray_;
    std::vector<Drop> flakes_;
    std::vector<Drop> motes_;  // pollen and seeds in the sun, fireflies by night (`speed`: how large)
    std::vector<Butterfly> butterflies_;
    float dark_ = 0.0f;        // 1: by night
    std::vector<Bit> bits_;
    std::vector<Leaf> leaves_;
    std::vector<Afloat> afloat_;
    std::vector<Runner> runners_;
    std::vector<float> litter_;  // those on the ground, ready to draw
    bool stirred_ = true;
    vec3 litter_eye_;
    int shade_ = 0;
    int blown_ = 0;            // (the cell the wind goes on from)
    float whirl_next_ = 6.0f;
    float time_ = 0.0f;
    float buried_ = 0.0f;  // (the snow the last time the litter was gathered)
    float due_ = 0.0f;
    unsigned picks_ = 1;
    vec3 eye_;
    vec3 sun_way_ = vec3(0.0f, 1.0f, 0.0f);
    std::vector<float> data_;
};
