// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// A model as distances: how far each point of a small lattice round it is from its surface (light_field.h puts them together into the
// distances round the camera). Nothing of the engine in here
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

struct DistanceShape {
    int size[3] = {0, 0, 0};             // points along x, y, z
    float low[3] = {0.0f, 0.0f, 0.0f};  // the first one's place, in the model's space
    float cell = 1.0f;                   // from one to the next
    float depth = 0.0f;                  // how deep inside it one can be
    float leaves = 0.0f;                 // a crown: how much of the light a unit of length in it takes (1 / length); 0: solid
    std::vector<uint8_t> points;         // 128 on the surface, 127 more is kReach cells outside, less is inside; x first, then y, then z

    static constexpr float kReach = 8.0f;
};

// flipped: its triangles face the other way (a mirrored object's copy of its model). leafy: cards of leaves, of whose area `covered` is leaf:
// the space they fill, not their surfaces. False: nothing there
bool MakeDistanceShape(const float* vertices, size_t vertex_count, const uint32_t* faces, size_t index_count, bool flipped, bool leafy, float covered,
                       DistanceShape* out);
