//-----------------------------------------------------------------------------
//           Name: sky.h
//      Developer: Wolfire Games LLC
//    Description:
//        License: Read below
//-----------------------------------------------------------------------------
//
//
//   Copyright 2022 Wolfire Games LLC
//
//   Licensed under the Apache License, Version 2.0 (the "License");
//   you may not use this file except in compliance with the License.
//   You may obtain a copy of the License at
//
//       http://www.apache.org/licenses/LICENSE-2.0
//
//   Unless required by applicable law or agreed to in writing, software
//   distributed under the License is distributed on an "AS IS" BASIS,
//   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
//   See the License for the specific language governing permissions and
//   limitations under the License.
//
//-----------------------------------------------------------------------------
#pragma once

#include <Graphics/clouds.h>
#include <Graphics/model.h>
#include <Asset/Asset/texture.h>
#include <Internal/datemodified.h>
#include <Weather/falling.h>
#include <Weather/rough.h>
#include <Weather/sand.h>
#include <Weather/snow.h>

#include <map>

class SceneGraph;

class Sky {
   private:
    TextureRef cube_map_texture_ref;
    TextureRef spec_cube_map_texture_ref;
    TextureRef original_spec_cube_map_texture_ref;

    const char* simple_tex_3d_flipped;
    const char* fog;
    const char* shader;

    // Overgrowth Online: a computed daylight sky instead of the dome's picture (natural_sky.glsl), in levels whose
    // "Custom Shader" has #NATURAL (the generated landscapes). Its sun is the level's light, in the same measure
   public:
    static bool Natural();

   private:
    void RenderNaturalFace(const float* proj_view);
    // ... and with moving clouds (clouds.h), its light brought to the land's cube map a face a frame: into live_cube_,
    // then blurred into the one in use
    void RefreshLight(const TextureRef* land);
    TextureRef live_cube_, land_ref_;
    int refresh_ = -1;  // the next step (-1: nothing to do)

   public:
    LiveSky live;
    Falling falling;  // the rain and the leaves under it
    SnowGround snow;  // what lies of it
    SandGround sand;  // (what is pressed into it)
    RoughGround rough;  // the ground's finer relief about the camera
    void DrawLeaves(class SceneGraph* scenegraph, class Camera* camera);
    void DrawRain(class SceneGraph* scenegraph, class Camera* camera);
    void UpdateLive(SceneGraph* scenegraph, const vec3& eye);  // once a frame, before the scene
    void DrawClouds(class Camera* camera, bool after_sky);  // asked after the sky and after the opaque scene; where `clouds_here` says so
    const TextureRef& ShadeMap() const { return live.ShadeMap(); }  // the clouds' shadows (LiveSky)
    int clouds_here = 0;  // the scene being drawn has them: 1 one of several screens, 2 the only one (engine.cpp)

    bool displaying_YCOCG_sky;
    bool lighting_changed;

    int64_t modified;
    bool cached;
    bool load_resources_queued;

    TextureAssetRef sky_texture_ref;
    TextureAssetRef horizon_texture_ref;
    Model sky_dome_model;
    Model sky_land_model;
    Model sky_box_model;
    Model horizon_model;

    enum CubeMapFlags {
        DRAW_LAND = 1 << 0,
        DRAW_HORIZON = 1 << 1
    };

    void RenderCubeMap(int flags, const TextureRef* land_texture_ref);

   public:
    Sky();
    void GetShaderNames(std::map<std::string, int>& shader_names);

    std::string dome_texture_name;
    std::string level_name;
    float sky_rotation;
    vec3 sky_tint;       // Current displayed tint
    vec3 sky_base_tint;  // Set by script parameters

    bool live_updated;

    void Draw(SceneGraph* scenegraph);
    void LightingChanged(bool terrain_exists);
    void Reload();
    void QueueLoadResources();
    void LoadResources();
    void Dispose();
    void BakeFirstPass();                                      // Just render the skydome to a cubemap
    void BakeSecondPass(const TextureRef* _land_texture_ref);  // Render skydome, ground plane, and horizon band

    void ResetSpecularCubeMapTexture();
    void SetSpecularCubeMapTexture(TextureRef new_spec_cube_map_texture_ref);
    TextureRef GetSpecularCubeMapTexture();
};
