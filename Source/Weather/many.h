// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: one small sheet drawn many times over, each with numbers of its own (falling.cpp, storm.cpp)
#pragma once

#include <Graphics/graphics.h>
#include <Graphics/vbocontainer.h>
#include <Graphics/vboringcontainer.h>

#include <vector>

namespace Weather {

// (-1 .. 1 twice; a leaf's: three across, five along)
struct Quad {
    VBOContainer corners, faces;
    int count = 0;
    void Make(int across, int along) {
        if (count != 0) {
            return;
        }
        std::vector<GLfloat> c;
        std::vector<GLuint> f;
        for (int y = 0; y < along; ++y) {
            for (int x = 0; x < across; ++x) {
                c.push_back(2.0f * x / (across - 1) - 1.0f);
                c.push_back(2.0f * y / (along - 1) - 1.0f);
            }
        }
        for (int y = 0; y + 1 < along; ++y) {
            for (int x = 0; x + 1 < across; ++x) {
                const GLuint a = y * across + x, b = a + across;
                for (GLuint i : {a, a + 1, b + 1, a, b + 1, b}) {
                    f.push_back(i);
                }
            }
        }
        corners.Fill(kVBOFloat | kVBOStatic, (GLuint)(c.size() * sizeof(GLfloat)), c.data());
        faces.Fill(kVBOElement | kVBOStatic, (GLuint)(f.size() * sizeof(GLuint)), f.data());
        count = (int)f.size();
    }
};

inline void DrawMany(VertexLayout& layout, Quad& quad, int shader, std::vector<float>& data, int floats) {
    static VBORingContainer many(512 * 1024, kVBOFloat | kVBODynamic | kVBOFrame);
    many.Fill((GLuint)(data.size() * sizeof(float)), data.data());
    // (each attribute's: the corner's, then those of one of many)
    GLuint buffers[8];
    GLintptr offsets[8];
    GLsizei strides[8];
    for (int i = 0; i < layout.Count(); ++i) {
        buffers[i] = i == 0 ? quad.corners.id() : many.id();
        offsets[i] = i == 0 ? 0 : (GLintptr)many.offset();
        strides[i] = (i == 0 ? 2 : floats) * (GLsizei)sizeof(GLfloat);
    }
    Graphics* graphics = Graphics::Instance();
    graphics->BeginVertexLayout(layout, shader, (1u << layout.Count()) - 1u, buffers, offsets, strides, quad.faces.id());
    graphics->DrawElementsInstanced(GL_TRIANGLES, quad.count, GL_UNSIGNED_INT, 0, (unsigned)(data.size() / floats));
    graphics->EndVertexLayout();
    graphics->ResetVertexAttribArrays();
}

}  // namespace Weather
