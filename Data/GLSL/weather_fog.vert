#version 150
#extension GL_ARB_shading_language_420pack : enable
// Copyright (c) 2026 crxhvrd
// SPDX-License-Identifier: GPL-3.0-only
// GNU GPL version 3 with additional permissions: see LICENSES/README.md
in vec2 corner;

void main() {
    gl_Position = vec4(corner, 0.5, 1.0);
}
