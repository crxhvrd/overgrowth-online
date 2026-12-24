// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
#include "fogbank.h"
#include "air.h"
#include "many.h"
#include "storm.h"

#include <Graphics/camera.h>
#include <Graphics/clouds.h>
#include <Graphics/graphics.h>
#include <Graphics/raytrace.h>
#include <Graphics/shaders.h>
#include <Graphics/sky.h>
#include <Graphics/textures.h>
#include <Internal/config.h>
#include <Internal/profiler.h>
#include <Internal/timer.h>
#include <Main/scenegraph.h>
#include <Math/vec3math.h>

#include <vector>

extern Timer game_timer;
extern bool g_simple_shadows;
extern bool g_level_shadows;

namespace Weather {

namespace {

// (weather_air.glsl's kFogCells, kFogTiles)
const int kWide = 160 * 8, kHigh = 90 * 8;

struct Eye {
    vec3 at, right, up, forward;
};

struct {
    TextureRef cells[2], sum;
    int now = 0;
    int turn = 0;
    bool gathered = false;  // the last frame had it too
    vec4 volume = vec4(0.0f, 0.0f, 0.0f, 0.0f);
    Eye before;
} f;

void Fill(int shader) {
    static VertexLayout layout;
    static Quad quad;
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

}  // namespace

vec4 FogVolume(bool one_screen, float width, float height) {
    static const bool plain = config["weather_fog_plain"].toNumber<bool>();  // (diagnostics)
    const bool on = one_screen && !plain && Up().fog[0] > 0.0f && width > 0.0f && height > 0.0f;
    if (one_screen && !on) {
        f.gathered = false;
    }
    f.volume = on ? vec4(1.0f / width, 1.0f / height, 1.0f, 0.0f) : vec4(0.0f, 0.0f, 0.0f, 0.0f);
    return f.volume;
}

vec4 FogVolume() {
    return f.volume;
}

void ClearFog() {
    if (f.sum.valid()) {
        Textures::Instance()->PinUnit(TEX_FOG, false);
    }
    f.cells[0] = f.cells[1] = f.sum = TextureRef();
    f.gathered = false;
    f.volume = vec4(0.0f, 0.0f, 0.0f, 0.0f);
}

void FillFog(SceneGraph* scenegraph, Camera* camera) {
    if (f.volume[2] <= 0.0f) {
        return;
    }
    PROFILER_GPU_ZONE(g_profiler_ctx, "Fog volume");
    Graphics* graphics = Graphics::Instance();
    Shaders* shaders = Shaders::Instance();
    Textures* textures = Textures::Instance();
    if (!f.sum.valid()) {
        for (TextureRef* t : {&f.cells[0], &f.cells[1], &f.sum}) {
            const bool light = t == &f.sum;
            *t = textures->makeRectangularTexture(kWide, kHigh, light ? GL_RGBA16F : GL_RG16F, light ? GL_RGBA : GL_RG);
            textures->SetTextureName(*t, "Weather::Fog");
        }
        f.gathered = false;
    }
    const mat4 back = invert(camera->GetViewMatrix()), plain = camera->GetUnjitteredProjMatrix();
    Eye eye;
    eye.at = camera->GetPos();
    eye.right = normalize(back.GetRotatedvec3(vec3(1.0f, 0.0f, 0.0f))) / plain.entries[0];
    eye.up = normalize(back.GetRotatedvec3(vec3(0.0f, 1.0f, 0.0f))) / plain.entries[5];
    eye.forward = normalize(back.GetRotatedvec3(vec3(0.0f, 0.0f, -1.0f)));
    if (f.gathered && length(eye.at - f.before.at) > 25.0f) {
        f.gathered = false;  // (it has jumped)
    }
    const auto look = [&](int shader) {
        shaders->setProgram(shader);
        shaders->SetUniformVec3("eye", eye.at);
        shaders->SetUniformVec3("view_right", eye.right);
        shaders->SetUniformVec3("view_up", eye.up);
        shaders->SetUniformVec3("view_forward", eye.forward);
        shaders->SetUniformVec4("weather_fog", Up().fog);
        shaders->SetUniformVec3("ws_light", scenegraph->primary_light.pos);
    };
    const int last = f.now;
    f.now ^= 1;
    ++f.turn;
    GLState state;
    state.blend = state.cull_face = state.depth_test = state.depth_write = false;
    graphics->setGLState(state);
    graphics->PushViewport();
    graphics->PushRenderTarget();
    {
        PROFILER_GPU_ZONE(g_profiler_ctx, "Light");
        graphics->BindRenderTarget(f.cells[f.now]);
        graphics->setViewport(0, 0, kWide, kHigh);
        const bool rays = Raytrace::RaysReady();
        const int shader = shaders->returnProgram(rays ? "weather_fog #LIGHT #RT_REFLECTIONS" : "weather_fog #LIGHT");
        look(shader);
        const Air& air = Now();
        shaders->SetUniformVec4("weather_wind", vec4(air.wind[0], air.wind[1], air.gone[0], air.gone[1]));
        shaders->SetUniformFloat("time", game_timer.GetRenderTime());
        shaders->SetUniformVec3("eye_before", f.before.at);
        shaders->SetUniformVec3("before_right", f.before.right);
        shaders->SetUniformVec3("before_up", f.before.up);
        shaders->SetUniformVec3("before_forward", f.before.forward);
        shaders->SetUniformInt("turn", f.turn & 1023);
        shaders->SetUniformInt("go_on", f.gathered ? 1 : 0);
        const LiveSky::Shade& shade = LiveSky::Shadows();
        shaders->SetUniformVec4("cloud_shade", vec4(shade.shade[0], shade.shade[1], shade.shade[2], shade.shade[3]));
        shaders->SetUniformVec4("cloud_shade_at", vec4(shade.at[0], shade.at[1], shade.at[2], shade.at[3]));
        shaders->SetUniformFloat("cloud_mean", shade.mean);
        if (!rays) {
            std::vector<mat4> maps(4);
            for (int i = 0; i < 4; ++i) {
                maps[i] = camera->biasMatrix * graphics->cascade_shadow_mat[i];
            }
            const bool any = graphics->cascade_shadow_depth_ref.valid();
            shaders->SetUniformMat4Array("shadow_matrix", maps);
            shaders->SetUniformInt("maps", !any ? 0 : g_simple_shadows || !g_level_shadows ? 1 : 4);
            if (any) {
                textures->bindTexture(graphics->cascade_shadow_depth_ref, 4);
            }
        }
        textures->bindTexture(f.cells[last], 0);
        Fill(shader);
    }
    {
        PROFILER_GPU_ZONE(g_profiler_ctx, "Sum");
        graphics->BindRenderTarget(f.sum);
        graphics->setViewport(0, 0, kWide, kHigh);
        const int shader = shaders->returnProgram("weather_fog #SUM");
        look(shader);
        shaders->SetUniformVec4("weather_bow", Up().bow);
        shaders->SetUniformVec4("weather_flash", Up().flash);
        textures->bindTexture(f.cells[f.now], 0);
        textures->bindTexture(scenegraph->sky->GetSpecularCubeMapTexture(), 2);
        Fill(shader);
    }
    graphics->PopRenderTarget();
    graphics->PopViewport();
    graphics->ResetVertexAttribArrays();
    textures->PinUnit(TEX_FOG, false);
    textures->bindTexture(f.sum, TEX_FOG);
    textures->PinUnit(TEX_FOG, true);
    f.before = eye;
    f.gathered = true;
}

}  // namespace Weather
