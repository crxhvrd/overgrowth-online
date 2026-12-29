// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Global illumination without ray tracing hardware, the graphics card's side: the distances round the camera put together brick by brick
// (gi_field_build.comp), the light grid's rays sent through them and the picture's light read from the grid (gi_field.comp, rt_grid.glsl).
// What goes into the distances, and when: light_field.h
#pragma once

#include <Graphics/Vulkan/vk_rt.h>

#include <cstdint>
#include <vector>

namespace VkField {

constexpr int kBoxes = 4;
constexpr int kAcross[3] = {128, 64, 128};  // a box's points (gi_field_build.comp's kPoints)
constexpr int kBrick = 8;
constexpr float kFar = 4.0f;        // the distances are kept up to so many points away
constexpr uint32_t kPictures = 2048;  // colour textures whose average is kept

// (gi_field_build.comp's)
struct Brick {
    int32_t at[4];
    uint32_t first, count, pad[2];
};
struct Kind {
    float low[3], cell;
    int32_t size[3];
    uint32_t start;
    float depth, leaves, pad[2];
};
struct Thing {
    float to_model[12];
    uint32_t kind, picture, mask, tint;
};

// What is new in the distances this frame
struct Work {
    std::vector<Brick> bricks[kBoxes];
    std::vector<uint32_t> list;
    std::vector<Thing> things;
    std::vector<Kind> kinds;
    std::vector<uint8_t> shapes;  // to go to the models' distances from `shapes_at` on
    size_t shapes_at = 0;
    struct Average {
        GLuint texture;
        uint32_t slot;
    };
    std::vector<Average> averages;
    const std::vector<float>* heights = nullptr;  // the land's, when they are new (none: as they were)
    bool land = false;
    int land_across = 0;      // how many heights a side
    float land_wide = 1.0f;   // metres
    GLuint land_color = 0;
    float low[kBoxes][3] = {}, cell[kBoxes] = {};  // where each box begins; its points' distance, 0: not there yet
    bool start_over = false;  // the grid's light belongs to another place
};

bool Available();
// The most bytes `Work::shapes` may come to in all
size_t ShapesRoom();
// Puts the frame's work in and lights the picture. `pass`: depth, mask, gi_sh0, gi_sh1 and GI's parameters, as VkRt::TraceLighting takes them;
// `mask`: the mask is written too (no ray tracing did). False: nothing drawn, the work isn't done
bool Light(const VkRt::LightingPass& pass, const Work& work, bool mask);

}  // namespace VkField
