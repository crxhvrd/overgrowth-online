// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// What the light grid's rays meet where no ray tracing hardware is used (config gi_field): the land, rocks, trunks, buildings and crowns round
// the camera as distances, in four boxes one in another. This half knows the level: each model's distances made once (distance_shape.h, on a
// thread of its own), and which bricks of the boxes must be put together anew as the camera goes on or a thing changes. The other half,
// on the graphics card: Vulkan/vk_field.h
#pragma once

#include <Math/vec3.h>

class EnvObject;
class SceneGraph;
namespace VkField {
struct Work;
}

namespace LightField {

// (SceneGraph's: an object was loaded, moved, switched on or off, looks different; it goes)
void Changed(EnvObject* obj);
void Removed(EnvObject* obj);

// The scene's frame: what is new. `step`: the grid's first box' points are so far apart (metres). Valid until the next call; NULL: nothing to go by yet
const VkField::Work* Update(SceneGraph* scenegraph, const vec3& eye, float step);
// ... and it is in (else all of it comes again)
void Done(bool done);
// Not in use: nothing is kept
void Off();

}  // namespace LightField
