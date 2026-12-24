// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: startup_screen.h
#include "startup_screen.h"

#include <Asset/assetmanager.h>
#include <Graphics/Vulkan/vk_frame.h>
#include <Graphics/font_renderer.h>
#include <Graphics/graphics.h>
#include <Graphics/reversez.h>
#include <Graphics/shaders.h>
#include <Graphics/text.h>
#include <Graphics/textures.h>
#include <Graphics/vbocontainer.h>
#include <Internal/filesystem.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

extern ASTextContext g_as_text_context;

namespace {

const char* kMenuFont = "Data/Fonts/edosz.ttf";
const char* kPlainFont = "Data/Fonts/Lato-Regular.ttf";
const float kLong = 4.0f;  // seconds; longer than that: why it takes so long

// A picture over a part of the screen: pixels, from the top left
void Put(const TextureAssetRef& texture, float x, float y, float wide, float high, const vec4& color) {
    Graphics* graphics = Graphics::Instance();
    Shaders* shaders = Shaders::Instance();
    const int shader = shaders->returnProgram("simple_2d #TEXTURE #FLIPPED");
    shaders->createProgram(shader);
    shaders->setProgram(shader);

    GLState state;
    state.blend = true;
    state.cull_face = false;
    state.depth_write = false;
    state.depth_test = false;
    graphics->setGLState(state);

    static const GLfloat corners[] = {0, 0, 0, 0, 1, 0, 1, 0, 1, 1, 1, 1, 0, 1, 0, 1};
    static const GLuint faces[] = {0, 1, 2, 0, 2, 3};
    static VBOContainer corners_vbo, faces_vbo;
    static VertexLayout layout;
    if (layout.Count() == 0) {
        corners_vbo.Fill(kVBOFloat | kVBOStatic, sizeof(corners), (void*)corners);
        faces_vbo.Fill(kVBOElement | kVBOStatic, sizeof(faces), (void*)faces);
        layout.Add("vert_coord", 0, 2);
        layout.Add("tex_coord", 0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(GLfloat));
    }
    GLuint buffers[2] = {corners_vbo.id(), corners_vbo.id()};
    GLintptr offsets[2] = {0, 0};
    GLsizei strides[2] = {4 * sizeof(GLfloat), 4 * sizeof(GLfloat)};
    graphics->BeginVertexLayout(layout, shader, 0x3, buffers, offsets, strides, faces_vbo.id());

    const float w = (float)graphics->window_dims[0], h = (float)graphics->window_dims[1];
    glm::mat4 to = ReverseZ(glm::ortho(0.0f, w, 0.0f, h));
    to = glm::translate(to, glm::vec3(x, h - y - high, 0.0f));
    to = glm::scale(to, glm::vec3(wide, high, 1.0f));
    shaders->SetUniformMat4(shaders->returnShaderVariable("mvp_mat", shader), (GLfloat*)&to);
    vec4 c = color;
    shaders->SetUniformVec4(shaders->returnShaderVariable("color", shader), &c[0]);
    Textures::Instance()->bindTexture(texture, 0);
    graphics->DrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
    graphics->EndVertexLayout();
    graphics->BindElementVBO(0);
    graphics->BindArrayVBO(0);
    graphics->ResetVertexAttribArrays();
}

int Wide(const char* font, int size, const std::string& words) {
    return g_as_text_context.ASGetTextAtlasMetrics(font, size, 0, words).bounds[2];
}

void Words(const char* font, int size, const std::string& words, float x, float y, const vec4& color) {
    const int off = std::max(1, size / 18);
    g_as_text_context.ASDrawTextAtlas(font, size, 0, words, (int)x + off, (int)y + off, vec4(0.0f, 0.0f, 0.0f, color[3] * 0.8f));
    g_as_text_context.ASDrawTextAtlas(font, size, 0, words, (int)x, (int)y, color);
    Textures::Instance()->InvalidateBindCache();
}

}  // namespace

StartupScreen::StartupScreen(AssetManager* assets) {
    // (no script has set these up yet: AttachTextCanvasTextureToASContext)
    g_as_text_context.font_renderer = FontRenderer::Instance();
    g_as_text_context.graphics = Graphics::Instance();
    const std::string menus = "Textures/ui/menus/main/";
    std::vector<std::string> pictures;  // (menu_common.as, GetRandomBackground)
    for (;;) {
        const std::string name = menus + "bg/background_" + std::to_string(pictures.size()) + ".jpg";
        if (!FileExists(("Data/" + name).c_str(), kAnyPath)) {
            break;
        }
        pictures.push_back(name);
    }
    const unsigned flags = PX_NOMIPMAP | PX_NOREDUCE;  // (as the menus load theirs: the same texture)
    if (!pictures.empty()) {
        const size_t now = (size_t)std::chrono::system_clock::now().time_since_epoch().count() / 1000;
        picture_name_ = pictures[(now ^ (now >> 13)) % pictures.size()];
        picture_ = assets->LoadSync<TextureAsset>("Data/" + picture_name_, flags, 0x0);
    }
    name_ = assets->LoadSync<TextureAsset>("Data/" + menus + "overgrowth.png", flags, 0x0);
    white_ = assets->LoadSync<TextureAsset>("Data/" + menus + "white_square.png", flags, 0x0);
}

void StartupScreen::Draw(float done, float seconds) {
    VkFrame::Sync();
    Graphics* graphics = Graphics::Instance();
    Textures* textures = Textures::Instance();
    const float w = (float)graphics->window_dims[0], h = (float)graphics->window_dims[1];
    graphics->setViewport(0, 0, graphics->window_dims[0], graphics->window_dims[1]);
    graphics->SetClearColor(vec4(0.0f));
    graphics->Clear(true);

    // (never back, and smoothly there)
    const float passed = std::max(0.0f, std::min(0.1f, seconds - last_));
    last_ = seconds;
    shown_ += std::max(0.0f, std::min(1.0f, done) - shown_) * (1.0f - std::exp(-passed * 9.0f));
    const float in = std::min(1.0f, seconds / 0.35f);

    if (picture_.valid()) {  // (over the whole screen, what is too much of it cut off)
        const float across = (float)textures->getWidth(picture_), along = std::max(1.0f, (float)textures->getHeight(picture_));
        const float scale = std::max(w / std::max(1.0f, across), h / along);
        Put(picture_, (w - across * scale) * 0.5f, (h - along * scale) * 0.5f, across * scale, along * scale, vec4(in, in, in, 1.0f));
    }
    const float unit = std::min(h, w * 9.0f / 16.0f) / 1080.0f;
    if (white_.valid()) {  // (darker towards the bottom, under the words)
        const int steps = 64;  // (each on whole pixels: where two overlapped there was a line)
        const float high = 330.0f * unit;
        for (int i = 0; i < steps; ++i) {
            const float t = (i + 1.0f) / steps;
            const float top = std::round(h - high + high * i / steps), low = std::round(h - high + high * (i + 1) / steps);
            Put(white_, 0.0f, top, w, low - top, vec4(0.0f, 0.0f, 0.0f, 0.78f * t * t * (3.0f - 2.0f * t)));
        }
    }
    if (name_.valid()) {
        const float across = (float)textures->getWidth(name_), along = std::max(1.0f, (float)textures->getHeight(name_));
        const float wide = 900.0f * unit, high = wide * along / std::max(1.0f, across);
        Put(name_, (w - wide) * 0.5f, h * 0.36f - high * 0.5f, wide, high, vec4(1.0f, 1.0f, 1.0f, in));
    }

    const float left = 110.0f * unit, right = w - left, bar = h - 96.0f * unit, thick = std::max(2.0f, 5.0f * unit);
    if (white_.valid()) {
        Put(white_, left, bar, right - left, thick, vec4(1.0f, 1.0f, 1.0f, 0.20f * in));
        Put(white_, left, bar, (right - left) * shown_, thick, vec4(0.92f, 0.90f, 0.86f, in));
    }
    const int large = std::max(16, (int)(46.0f * unit)), small = std::max(12, (int)(23.0f * unit));
    const vec4 color(0.86f, 0.86f, 0.86f, in);
    Words(kMenuFont, large, "Preparing shaders", left, bar - 64.0f * unit, color);
    const std::string percent = std::to_string((int)(shown_ * 100.0f + 0.5f)) + "%";
    Words(kMenuFont, large, percent, right - Wide(kMenuFont, large, percent), bar - 64.0f * unit, color);
    const float hint = std::max(0.0f, std::min(1.0f, (seconds - kLong) / 0.6f));
    if (hint > 0.0f) {
        Words(kPlainFont, small, "This takes longer the first time, and after an update of the game or the graphics driver", left, bar + 42.0f * unit,
              vec4(0.72f, 0.72f, 0.72f, hint));
    }
    textures->InvalidateBindCache();
    graphics->SwapToScreen();
    graphics->ClearGLState();
}
