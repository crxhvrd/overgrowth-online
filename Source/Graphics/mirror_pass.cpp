// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: see mirror_pass.h
#include "mirror_pass.h"

#include <Graphics/camera.h>
#include <Graphics/graphics.h>
#include <Graphics/pbr_material.h>
#include <Graphics/raytrace.h>
#include <Graphics/render_backend.h>
#include <Graphics/shaders.h>
#include <Graphics/temporal.h>
#include <Graphics/textures.h>
#include <Internal/config.h>
#include <Internal/profiler.h>
#include <Main/scenegraph.h>
#include <Math/vec3math.h>
#include <Objects/terrainobject.h>
#include <Weather/many.h>
#include <Graphics/sky.h>
#include <Graphics/Vulkan/vk_rt.h>

extern Config config;

namespace MirrorPass {
namespace {

struct {
    TextureRef traced;
    int width = 0, height = 0;
    int turn = 0;
    vec3 right, up, forward;
} m;

void Fill(int shader) {
    static VertexLayout layout;
    static Weather::Quad quad;
    quad.Make(2, 2);
    if (layout.Count() == 0) {
        layout.Add("corner", 0, 2);
    }
    Graphics* graphics = Graphics::Instance();
    GLuint buffers[1] = {quad.corners.id()};
    GLintptr offsets[1] = {0};
    GLsizei strides[1] = {2 * (GLsizei)sizeof(GLfloat)};
    graphics->BeginVertexLayout(layout, shader, 1u, buffers, offsets, strides, quad.faces.id());
    graphics->DrawElements(GL_TRIANGLES, quad.count, GL_UNSIGNED_INT, 0);
    graphics->EndVertexLayout();
}

void Look() {
    Graphics* graphics = Graphics::Instance();
    Shaders* shaders = Shaders::Instance();
    Textures* textures = Textures::Instance();
    shaders->SetUniformVec3("mirror_right", m.right);
    shaders->SetUniformVec3("mirror_up", m.up);
    shaders->SetUniformVec3("mirror_forward", m.forward);
    shaders->SetUniformVec2("mirror_pixel", vec2(1.0f / graphics->scene_dims[0], 1.0f / graphics->scene_dims[1]));
    textures->bindTexture(graphics->screen_mirror_normal_tex, 0);
    textures->bindTexture(graphics->screen_mirror_share_tex, 1);
    textures->bindTexture(graphics->screen_depth_tex, 18);
}

void Plain(bool add) {
    GLState state;
    state.blend = add;
    state.cull_face = state.depth_test = state.depth_write = false;
    Graphics::Instance()->setGLState(state);
}

}  // namespace

bool Wanted() {
    const bool off = config.HasKey("rt_mirror_pass") && !config["rt_mirror_pass"].toNumber<bool>();  // (diagnostics)
    return !off && UseVulkan() && Temporal::Enabled() && !Temporal::RayReconstructionWanted() && VkRt::Available() && VkRt::DrawsCanTrace() &&
           Graphics::Instance()->config_.FSAA_samples() < 2;
}

bool On(SceneGraph* scenegraph) {
    return Graphics::Instance()->mirror_guides && g_pbr_level && scenegraph->terrain_object_ && Raytrace::MaskReady() && Raytrace::ReflectionsReady() &&
           Wanted();
}

void Trace(int shader) {
    Graphics* graphics = Graphics::Instance();
    Shaders* shaders = Shaders::Instance();
    Look();
    {
        PROFILER_GPU_ZONE(g_profiler_ctx, "Rough");
        Plain(false);
        graphics->BindRenderTarget(m.traced);
        graphics->setViewport(0, 0, m.width, m.height);
        shaders->SetUniformInt("mirror_turn", m.turn);
        Fill(shader);
    }
    {
        PROFILER_GPU_ZONE(g_profiler_ctx, "Mirrors");
        Plain(true);
        graphics->SetBlendFunc(GL_ONE, GL_ONE);
        graphics->BindRenderTarget(graphics->screen_color_tex);
        graphics->setViewport(0, 0, graphics->scene_dims[0], graphics->scene_dims[1]);
        shaders->SetUniformInt("mirror_turn", -1);
        Fill(shader);
    }
}

void Draw(SceneGraph* scenegraph, Camera* camera) {
    PROFILER_GPU_ZONE(g_profiler_ctx, "RT mirror pass");
    Graphics* graphics = Graphics::Instance();
    Shaders* shaders = Shaders::Instance();
    Textures* textures = Textures::Instance();
    const int width = (graphics->scene_dims[0] + 1) / 2, height = (graphics->scene_dims[1] + 1) / 2;
    if (!m.traced.valid() || m.width != width || m.height != height) {
        m.traced = textures->makeRectangularTexture(width, height, GL_RGBA16F, GL_RGBA);
        textures->SetTextureName(m.traced, "RT::Mirror Pass");
        m.width = width;
        m.height = height;
    }
    // (the picture as it was drawn: the temporal pass moves it by a part of a pixel each frame)
    const mat4 back = invert(camera->GetViewMatrix()), proj = camera->GetProjMatrix();
    m.right = normalize(back.GetRotatedvec3(vec3(1.0f, 0.0f, 0.0f))) / proj.entries[0];
    m.up = normalize(back.GetRotatedvec3(vec3(0.0f, 1.0f, 0.0f))) / proj.entries[5];
    m.forward = normalize(back.GetRotatedvec3(vec3(0.0f, 0.0f, -1.0f))) + m.right * proj.entries[8] + m.up * proj.entries[9];
    static const int kTurns[4] = {0, 3, 1, 2};
    static unsigned frame = 0;
    m.turn = kTurns[++frame & 3u];

    graphics->PushViewport();
    graphics->PushRenderTarget();
    scenegraph->terrain_object_->DrawMirrorPass();
    {
        PROFILER_GPU_ZONE(g_profiler_ctx, "Spread");
        const int shader = shaders->returnProgram("mirror_spread");
        shaders->setProgram(shader);
        Look();
        textures->bindTexture(scenegraph->sky->GetSpecularCubeMapTexture(), 2);
        textures->bindTexture(m.traced, 3);
        Plain(true);
        graphics->SetBlendFunc(GL_ONE, GL_ONE);
        graphics->BindRenderTarget(graphics->screen_color_tex);
        graphics->setViewport(0, 0, graphics->scene_dims[0], graphics->scene_dims[1]);
        Fill(shader);
    }
    graphics->SetBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    graphics->PopRenderTarget();
    graphics->PopViewport();
    graphics->ResetVertexAttribArrays();
}

}  // namespace MirrorPass
