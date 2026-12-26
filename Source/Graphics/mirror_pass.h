// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: a thin G-buffer and the reflections traced from it. The colour pass leaves each pixel's normal, roughness and how much of a
// reflection it shows (envobject.frag #MIRROR_GUIDES); once all that is solid is drawn, the rays go from those: a pixel in four, spread over its
// neighbours, or every pixel of what is all but a mirror. In the colour pass the rays ran for four pixels at a time, seen or not.
// Water, what is seen through and levels without #PBR trace in the colour pass as before; so does all with Ray Reconstruction, which wants it raw
#pragma once

class Camera;
class SceneGraph;

namespace MirrorPass {

// Are its two pictures kept with the scene's (Graphics)
bool Wanted();
// Does the scene drawn now leave them (from the shader suffix to Draw)
bool On(SceneGraph* scenegraph);
// All that is solid is drawn: add the reflections
void Draw(SceneGraph* scenegraph, Camera* camera);
// (the land's program #MIRROR_PASS is in use, with all the level's light set: TerrainObject)
void Trace(int shader);

}  // namespace MirrorPass
