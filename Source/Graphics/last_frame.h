// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the last frame's picture and depth, kept for what mirrors it while there is none of this frame's yet: puddles, drawn
// with the ground (envobject.frag, screen_mirror.glsl). Kept only while there are puddles and nothing traces their reflections.
#pragma once

#include <Math/mat4.h>

namespace LastFrame {

// The screen's one view is drawn, with `seen_by` (its projection and view). `traced`: rays had the reflections
void Keep(const mat4& seen_by, bool traced);
// Is it there, and the matrix it was drawn with
bool Ready();
const mat4& SeenBy();

}  // namespace LastFrame
