// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: snowy weather is winter (user 12-23). Air::look goes from summer, 0, to winter, 1, as it begins to snow, and back once
// the snow is gone. Broadleaf trees turn brown and drop their leaves, bit by bit, until they wear the game's own picture of the same twigs
// without them (every ray of light goes by that too); bushes wither; grass and turf are straw, thinner and shorter. Firs and pines stay
// as they are, under their snow. The drawing: envobject.vert and .frag (winter_leaf, grass_winter, snow_now.w)
#pragma once

#include <Math/vec4.h>

#include <string>

class SceneGraph;
class SnowGround;

namespace Weather {

// Once a frame: the trees' pictures, with leaves or bare
void DressTrees(SceneGraph* scenegraph);
void ClearWinter();
// Of a plant with this colour map: how far it has dropped its leaves (2: it wears its bare picture), how far they have turned, how new
// they are
vec4 WinterLeaf(const std::string& color_map);
// How much of the tuft of grass at a place is left, 0 none .. 1: withered, or under the snow (envobject.vert's blade_left); `stands`:
// how many of its kind there are at this time of the year (season.h)
float BladeLeft(const SnowGround& snow, float x, float z, float stands);

}  // namespace Weather
