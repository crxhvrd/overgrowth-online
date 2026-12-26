#version 150
#extension GL_ARB_shading_language_420pack : enable
// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
in vec2 corner;

void main() {
    gl_Position = vec4(corner, 0.5, 1.0);
}
