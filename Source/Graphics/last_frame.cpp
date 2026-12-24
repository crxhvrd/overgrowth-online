// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: see last_frame.h
#include "last_frame.h"

#include <Graphics/graphics.h>
#include <Graphics/textures.h>
#include <Graphics/render_backend.h>
#include <Internal/config.h>
#include <Internal/profiler.h>
#include <Weather/air.h>

extern Config config;

namespace LastFrame {
namespace {

TextureRef g_picture, g_depth;
int g_size[2] = {0, 0};
bool g_ready = false;
mat4 g_seen_by;

void Forget() {
    if (g_ready) {
        Textures::Instance()->PinUnit(TEX_LAST_PICTURE, false);
        Textures::Instance()->PinUnit(TEX_LAST_DEPTH, false);
    }
    g_ready = false;
}

}  // namespace

void Keep(const mat4& seen_by, bool traced) {
    const bool off = config.HasKey("puddle_mirror") && !config["puddle_mirror"].toNumber<bool>();  // (diagnostics)
    if (off || traced || !UseVulkan() || Weather::Now().puddles <= 0.0f) {
        Forget();
        return;
    }
    Graphics* graphics = Graphics::Instance();
    Textures* textures = Textures::Instance();
    const int width = graphics->scene_dims[0], height = graphics->scene_dims[1];
    if (!g_picture.valid() || g_size[0] != width || g_size[1] != height) {
        Forget();
        g_picture = textures->makeRectangularTexture(width, height, GL_RGBA16F, GL_RGBA);
        textures->SetTextureName(g_picture, "Last Frame::Picture");
        g_depth = textures->makeRectangularTexture(width, height, GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT);
        textures->SetTextureName(g_depth, "Last Frame::Depth");
        g_size[0] = width;
        g_size[1] = height;
    }
    PROFILER_GPU_ZONE(g_profiler_ctx, "Keep the frame for puddles");
    const PixelRect all(0, 0, width, height);
    graphics->PushRenderTarget();
    if (graphics->multisample_framebuffer_exists) {
        graphics->BlitColorBuffer();
        graphics->BlitDepthBuffer();
    }
    graphics->BlitRenderTarget(RenderTarget().Color(graphics->screen_color_tex), 0, all, RenderTarget().Color(g_picture), 0, all);
    graphics->BlitRenderTarget(RenderTarget().Depth(graphics->screen_depth_tex), 0, all, RenderTarget().Depth(g_depth), 0, all, true);
    graphics->PopRenderTarget();
    textures->bindTexture(g_picture, TEX_LAST_PICTURE);
    textures->bindTexture(g_depth, TEX_LAST_DEPTH);
    textures->PinUnit(TEX_LAST_PICTURE, true);
    textures->PinUnit(TEX_LAST_DEPTH, true);
    g_seen_by = seen_by;
    g_ready = true;
}

bool Ready() { return g_ready; }

const mat4& SeenBy() { return g_seen_by; }

}  // namespace LastFrame
