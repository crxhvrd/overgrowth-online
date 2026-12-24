// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: what a character touches the ground and what grows on it with (snow.cpp, meadow.cpp): each part of its body as a line
// along its longest side, `wide` across and `thick` up and down
#pragma once

#include <Graphics/skeleton.h>
#include <Math/mat4.h>
#include <Math/vec3math.h>
#include <Objects/movementobject.h>
#include <Objects/riggedobject.h>
#include <Physics/bulletobject.h>

#include <btBulletDynamicsCommon.h>

#include <algorithm>

namespace Weather {

// f(which bone, from, to, wide, thick, its velocity)
template <typename F>
void EachBodyBone(MovementObject* mo, F f) {
    const std::vector<PhysicsBone>& bones = mo->rigged_object()->skeleton().physics_bones;
    for (size_t which = 0; which < bones.size(); ++which) {
        const BulletObject* part = bones[which].bullet_object;
        if (part == NULL || part->body == NULL || !part->shape) {
            continue;
        }
        btTransform still;
        still.setIdentity();
        btVector3 lo, hi;
        part->shape->getAabb(still, lo, hi);
        const btVector3 half = (hi - lo) * 0.5f, mid = (hi + lo) * 0.5f;
        const int l = half.maxAxis();
        const float margin = 0.01f, h1 = half[(l + 1) % 3] - margin, h2 = half[(l + 2) % 3] - margin, thick = std::max(0.02f, std::min(h1, h2)), wide = std::max(0.03f, 0.45f * (h1 + h2));
        if (half[l] > 1.0f) {
            continue;
        }
        const mat4 turn = part->GetRotation();
        vec3 along(0.0f), middle((float)mid[0], (float)mid[1], (float)mid[2]);
        along[l] = std::max(0.0f, (float)half[l] - wide);
        along = turn * along;
        middle = part->GetPosition() + turn * middle;
        f(which, middle - along, middle + along, wide, thick, part->GetLinearVelocity());
    }
}

// f(from, to, wide, thick, its velocity)
template <typename F>
void EachBodyPart(MovementObject* mo, F f) {
    EachBodyBone(mo, [&](size_t, const vec3& a, const vec3& b, float wide, float thick, const vec3& way) { f(a, b, wide, thick, way); });
}

}  // namespace Weather
