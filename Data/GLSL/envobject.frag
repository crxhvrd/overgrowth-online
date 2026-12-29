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
#version 150
#extension GL_ARB_shading_language_420pack : enable

#og_version_major 1
#og_version_minor 5

/*#if defined(WATER)
#define NO_DECALS
#endif
*/
#define FIRE_DECAL_ENABLED
//#define RAINY

uniform float time;
uniform vec3 cam_pos;

#if defined(RT_LIGHTING)
// Overgrowth Online (RT): the sun's shadow and the ambient occlusion ray traced from the
// depth prepass and denoised (Raytrace): r the sun's visibility (-1: not traced), g the
// depth it was traced from, b the ambient light left
uniform sampler2D tex21;
#endif
#if defined(RT_GI) && (defined(PARTICLE) || defined(GPU_PARTICLE_FIELD) || defined(SKY) || defined(DEPTH_ONLY))
    #undef RT_GI  // (Overgrowth Online RT: GI is the main path's draws' alone)
#endif
#if defined(RT_LIGHTING) && defined(RT_GI)
// Overgrowth Online (RT): the light that comes to each pixel from around it, ray traced and
// denoised (Raytrace): in place of the ambient light where the pixel is the surface the
// depth prepass saw. NRD's spherical harmonics: SH0 (Y, Co, Cg, hit distance), SH1 (the
// direction * Y), resolved with the surface's own normal (NRD_SH_ResolveDiffuse)
uniform sampler2D tex22;
uniform sampler2D tex23;

// (the fourth channels: the light grid's change of colour from below to above, rt_grid.glsl; else none)
vec3 RtGiResolve(vec4 sh0, vec4 sh1, vec3 n) {
    float y = max(sh0.x * (1.0 / 3.0) + dot(sh1.xyz, n), 0.0);
    vec2 co_cg = sh0.yz * ((y + 1e-6) / (max(sh0.x, 0.0) + 1e-6)) + vec2(sh0.w, sh1.w) * (y * n.y);
    float t = y - co_cg.y;
    return max(vec3(t + co_cg.x, y + co_cg.y, t - co_cg.x), vec3(0.0));
}
#endif

//#define VOLCANO
//#define MISTY
//#define WATER_HORIZON

#if defined(SWAMP)
    const float kBeachLevel = 17.1;
#endif

#if defined(CAVE_ARENA)
    const float kBeachLevel = 101.31;
#endif

#if defined(SWAMP2)
    #if defined(MORE_REFLECT)
        const float kBeachLevel = -2.2;
    #else
        const float kBeachLevel = 83;
    #endif
#endif

#if defined(WATER_HORIZON)
    #if defined(ALT)
        const float kBeachLevel = 22.0;
    #else
        const float kBeachLevel = -4;
    #endif
#endif

#if defined(SNOW_EVERYWHERE)
    const float kBeachLevel = -3.3;
#endif

#if defined(SKY_ARK)
    const float kBeachLevel = 75.4;
#endif

//#define VOLUME_SHADOWS

#include "object_frag150.glsl"
#include "object_shared150.glsl"
#include "ambient_tet_mesh.glsl"

#if (defined(PLANT) && !defined(DETAIL_OBJECT)) || defined(RT_REFLECTIONS)
    #include "weather_wind.glsl"
    uniform vec4 winter_leaf;  // Overgrowth Online: how far its leaves are gone, have turned, how new they are (Weather::WinterLeaf)
#endif

#if defined(PARTICLE)
    uniform sampler2D tex0; // Colormap

    #if !defined(INSTANCED)
        uniform vec4 color_tint;
    #endif

    #if !defined(DEPTH_ONLY)
        uniform sampler2D tex1; // Normalmap
        uniform samplerCube tex2; // Diffuse cubemap
        uniform samplerCube tex3; // Diffuse cubemap
        uniform sampler2D tex5; // Screen depth texture TODO: make this work with msaa properly

        UNIFORM_SHADOW_TEXTURE

        UNIFORM_LIGHT_DIR

        #if !defined(INSTANCED)
            uniform float size;
        #endif

        uniform vec2 viewport_dims;
        uniform sampler3D tex16;

        #if defined(NO_REFLECTION_CAPTURE)
            #define ref_cap_cubemap tex0
        #else
            uniform sampler2DArray tex19;
            #define ref_cap_cubemap tex19
        #endif

        uniform mat4 reflection_capture_matrix[10];
        uniform mat4 reflection_capture_matrix_inverse[10];
        uniform int reflection_capture_num;

        uniform mat4 light_volume_matrix[10];
        uniform mat4 light_volume_matrix_inverse[10];
        uniform int light_volume_num;

        uniform float haze_mult;
    #endif

    #if defined(INSTANCED)
        const int kMaxInstances = 100;

        uniform InstanceInfo {
            vec4 instance_color[kMaxInstances];
            mat4 instance_transform[kMaxInstances];
        };
    #endif
#elif defined(GPU_PARTICLE_FIELD)
    UNIFORM_SHADOW_TEXTURE

    uniform samplerCube tex3;
    uniform vec3 ws_light;
#elif defined(SKY)
    uniform samplerCube tex0;
    uniform samplerCube tex1;
    uniform samplerCube tex2;

    UNIFORM_SHADOW_TEXTURE

    uniform vec3 tint;
    uniform float fog_amount;
    uniform float haze_mult;
    uniform vec3 ws_light;

    #if defined(NATURAL)
        // The open sky behind the live clouds (Source/Graphics/clouds.h; those come over the scene): its last two maps, each as
        // the wind has moved its high ice since
        uniform sampler2D tex24;
        uniform sampler2D tex25;
        uniform int live_sky;
        uniform vec4 live_last;  // xyz: moved by, w: the ice's height
        uniform vec4 live_now;
        uniform float live_blend;
        uniform vec4 live_star;    // toward the sun, wherever it is; how much of a night it is
        uniform vec4 live_moon;    // toward the moon; how much of a full one's light it gives
        uniform vec3 live_pole;    // the sky's north pole
        uniform vec3 stars_x;      // the stars' own axes: they turn with it
        uniform vec3 stars_y;
        uniform vec3 stars_z;

        #include "cloud_dome.glsl"
        #include "night_sky.glsl"

        vec4 LiveSky(vec3 d) {
            return mix(texture(tex24, dome_uv(dome_then(d, live_last.xyz, live_last.w))),
                       texture(tex25, dome_uv(dome_then(d, live_now.xyz, live_now.w))), live_blend);
        }
    #endif
#elif defined(DETAIL_OBJECT)
    #if defined(PLANT)
        #pragma transparent
    #endif

    #define base_color_tex tex6
    #define base_normal_tex tex7

    UNIFORM_COMMON_TEXTURES

    #if defined(PBR) && !defined(DEPTH_ONLY)
        uniform sampler2D tex24;  // Overgrowth Online: the material map (occlusion, roughness, metalness), where pbr_material.w
        #if defined(DETAILMAP4)
            uniform sampler2DArray tex25;  // ... the layers'
            uniform vec4 pbr_layer_roughness;
            uniform vec4 pbr_layer_reflectance;
            uniform vec4 pbr_layer_maps;  // (the slice, below 0 none)
            #if defined(TERRAIN)
                uniform vec4 pbr_layer_tiles;  // (a layer's own size: GroundTilesFor)
                #define LAYER_TILES(i) pbr_layer_tiles[i]
            #endif
        #endif
    #endif

    #if defined(PLANT)
        UNIFORM_TRANSLUCENCY_TEXTURE
    #endif

    uniform sampler2D base_color_tex;
    uniform sampler2D base_normal_tex;
    uniform float overbright;
    uniform float max_distance;
    uniform float tint_weight;
    uniform float leafy;  // Overgrowth Online: 1 a plant with leaves (a fern, honeysuckle), not grass: as the ones that stand by themselves
    uniform sampler2D tex18;

    UNIFORM_LIGHT_DIR

    uniform vec3 avg_color;
    uniform vec3 color_tint;

    uniform mat3 normal_matrix;
    uniform sampler3D tex16;

    uniform float haze_mult;

    #define tc0 frag_tex_coords
    #define tc1 base_tex_coord
#else
    UNIFORM_COMMON_TEXTURES

    #if defined(ROCK) && defined(NATURAL) && defined(PBR) && !defined(TERRAIN) && !defined(DEPTH_ONLY)
        #define SCANNED_ROCK  // (rock_scan.glsl. It has one skin, not four: no more than 32 things can be declared here, read or not)
    #endif

    #if defined(PBR) && !defined(DEPTH_ONLY) && !defined(SCANNED_ROCK)
        uniform sampler2D tex24;  // Overgrowth Online: the material map (occlusion, roughness, metalness), where pbr_material.w
        #if defined(DETAILMAP4)
            uniform sampler2DArray tex25;  // ... the layers'
            uniform vec4 pbr_layer_roughness;
            uniform vec4 pbr_layer_reflectance;
            uniform vec4 pbr_layer_maps;  // (the slice, below 0 none)
            #if defined(TERRAIN)
                uniform vec4 pbr_layer_tiles;  // (a layer's own size: GroundTilesFor)
                #define LAYER_TILES(i) pbr_layer_tiles[i]
            #endif
        #endif
    #endif

    #if defined(PLANT)
        UNIFORM_TRANSLUCENCY_TEXTURE
    #endif

    UNIFORM_LIGHT_DIR

    #if defined(DETAILMAP4) && !defined(SCANNED_ROCK)
        UNIFORM_DETAIL4_TEXTURES

        UNIFORM_AVG_COLOR4
    #endif

    #if defined(TERRAIN)
        uniform sampler2D tex14;
        #define warp_tex tex14
    #endif

    #if defined(CHARACTER)
        UNIFORM_BLOOD_TEXTURE
        UNIFORM_TINT_TEXTURE
        UNIFORM_FUR_TEXTURE
        UNIFORM_TINT_PALETTE
    #endif

    #if defined(ITEM)
        UNIFORM_BLOOD_TEXTURE
        UNIFORM_COLOR_TINT

        uniform mat3 model_rotation_mat;
    #endif

    uniform sampler3D tex16;
    uniform sampler2D tex17;
    uniform sampler2D tex18;

    #if defined(NO_REFLECTION_CAPTURE)
        #define ref_cap_cubemap tex0
    #else
        uniform sampler2DArray tex19;

        #define ref_cap_cubemap tex19
    #endif

    uniform mat4 reflection_capture_matrix[10];
    uniform mat4 reflection_capture_matrix_inverse[10];
    uniform int reflection_capture_num;

    uniform mat4 light_volume_matrix[10];
    uniform mat4 light_volume_matrix_inverse[10];
    uniform int light_volume_num;
    uniform mat4 prev_projection_view_mat;

    uniform float haze_mult;

    //#define EMISSIVE

    #if defined(TERRAIN)
    #elif defined(CHARACTER) || defined(ITEM)
    #else
        #define INSTANCED_MESH

        #if !defined(ATTRIB_ENVOBJ_INSTANCING)
            #if defined(UBO_BATCH_SIZE_8X)
                const int kMaxInstances = 256 * 8;
            #elif defined(UBO_BATCH_SIZE_4X)
                const int kMaxInstances = 256 * 4;
            #elif defined(UBO_BATCH_SIZE_2X)
                const int kMaxInstances = 256 * 2;
            #else
                const int kMaxInstances = 256 * 1;
            #endif

            struct Instance {
                vec3 model_scale;
                vec4 model_rotation_quat;
                vec4 color_tint;
                vec4 detail_scale;  // TODO: DETAILMAP4 only?
            };

            uniform InstanceInfo {
                Instance instances[kMaxInstances];
            };
        #endif
    #endif
#endif // PARTICLE

#if defined(CAN_USE_LIGHT_PROBES)
    uniform usamplerBuffer ambient_grid_data;
    uniform usamplerBuffer ambient_color_buffer;
    uniform int num_light_probes;
    uniform int num_tetrahedra;

    uniform vec3 grid_bounds_min;
    uniform vec3 grid_bounds_max;
    uniform int subdivisions_x;
    uniform int subdivisions_y;
    uniform int subdivisions_z;
#endif

uniform mat4 shadow_matrix[4];
uniform mat4 projection_view_mat;

#include "decals.glsl"
#if !defined(DEPTH_ONLY)
    #include "weather_ground.glsl"  // Overgrowth Online: rain and wind
#include "water_near.glsl"
    #if defined(NATURAL)
        #include "plant_green.glsl"
        #include "far_meadow.glsl"
        #include "rock_scan.glsl"
    #endif
    #include "light_through.glsl"
    #include "weather_snow.glsl"
#if defined(TERRAIN) && defined(DETAILMAP4) && !defined(DEPTH_ONLY)
#include "weather_sand.glsl"
    #if defined(PBR) && !defined(RT_REFLECTIONS)
        #define PUDDLE_MIRROR  // (with ray tracing off: rt_reflect.glsl has them else)
        uniform sampler2D tex42;  // the last frame, and its depth
        uniform sampler2D tex43;
        #include "screen_mirror.glsl"
    #endif
#endif
    #if defined(CHARACTER)
        #include "weather_body.glsl"
    #endif
    #if defined(FUR_SHELL)
        float fur_up = 1.0;  // (Overgrowth Online: how far up its hair this is, 0 .. 1, and which hair)
        uint fur_id = 0u;
        float fur_told = 1.0;       // (FurTold)
    #endif
    float land_up = 1.0;            // the lie of the land here
    float mossy = 0.0;              // how much of what is seen is moss (light_through.glsl)
    vec3 land_n = vec3(0.0, 1.0, 0.0);
    float rough_hollow = 0.0;       // (weather_rough.glsl)
    float meadow_share = 0.0, meadow_lit = 1.0;  // (far_meadow.glsl)
    float rough_low = 0.0;          // 1 between the lumps on it, -1 on them (#ROUGH_GROUND)
#endif

#if defined(RT_REFLECTIONS) && (defined(PARTICLE) || defined(GPU_PARTICLE_FIELD) || defined(SKY) || defined(DETAIL_OBJECT) || defined(DEPTH_ONLY))
    #undef RT_REFLECTIONS  // (Overgrowth Online RT: reflections are traced in the main path's draws only)
#endif
#if defined(NATURAL) && !defined(DEPTH_ONLY) && !defined(SHADOW_CASCADE) && !defined(SKY)
    #define LIVE_CLOUD_SHADOWS
    uniform sampler2D tex26;
    uniform sampler2D tex30;  // the fog's volume (weather_air.glsl)
#endif
float CloudShadow(vec3 pos);
#include "rt_reflect.glsl"

in vec3 world_vert;

#if defined(PARTICLE)
    in vec2 tex_coord;

    #if defined(NORMAL_MAP_TRANSLUCENT) || defined(WATER) || defined(SPLAT)
        in vec3 tangent_to_world1;
        in vec3 tangent_to_world2;
        in vec3 tangent_to_world3;
    #endif

    flat in int instance_id;
#elif defined(GPU_PARTICLE_FIELD)
    in vec2 tex_coord;
    in float alpha;
    flat in int instance_id;
#elif defined(DETAIL_OBJECT)
    in vec2 frag_tex_coords;
    in vec2 base_tex_coord;
    in mat3 tangent_to_world;
    in float grass_tip;
    in vec4 grass_foot;
    in vec4 grass_sun;
    in vec4 grass_clip;
    in float grass_over;
    in float grass_dissolve;
#elif defined(ITEM)
    #if !defined(DEPTH_ONLY)
        #if !defined(NO_VELOCITY_BUF)
            in vec3 vel;
        #endif

        #if defined(TANGENT)
            in vec3 frag_normal;
        #endif
    #endif

    in vec2 frag_tex_coords;
#elif defined(TERRAIN)
    #if defined(DETAILMAP4)
        in vec3 frag_tangent;
    #endif

    #if !defined(SIMPLE_SHADOW)
        //in float alpha;
    #endif

    in vec4 frag_tex_coords;
    #if defined(SNOW_SHELL)
        in float snow_over;  // (envobject.vert)
    in float snow_ice;
    #include "water_ice_snow.glsl"
        in float snow_out;
    #endif
    #if defined(SAND_SHELL)
        in float sand_down;  // (envobject.vert)
    #endif
    #if defined(ROUGH_SHELL)
        in float rough_high;  // (envobject.vert)
        in float rough_out;
    #endif
    #if (defined(ROUGH_SHELL) || defined(SAND_SHELL)) && !defined(DEPTH_ONLY)
        #define ROUGH_GROUND
        #include "weather_rough.glsl"
        uniform vec4 rough_at;
    #endif
    #if defined(SAND_CUT)
        uniform vec4 sand_shell;
        #if defined(DEPTH_ONLY)
            uniform sampler2D tex40;
        #endif
    #endif
#elif defined(CHARACTER)
    uniform vec4 team_look;  // (Overgrowth Online: an arena team's light on the edges: colour, strength)
    in vec2 fur_tex_coord;

    #if defined(FUR_SHELL)
        #include "fur.glsl"
    #endif

    #if defined(TANGENT)
        in mat3 tan_to_obj;
    #endif

    #if !defined(DEPTH_ONLY)
        in vec3 concat_bone1;
        in vec3 concat_bone2;
        in vec2 tex_coord;
        in vec2 morphed_tex_coord;
        in vec3 orig_vert;
        in vec4 body_touch;
        in float body_wash;
        in vec4 body_sanded;
        in vec4 body_muddied;

        #if !defined(NO_VELOCITY_BUF)
            in vec3 vel;
        #endif
    #endif
#elif defined(SKY)
    // Section empty right now
#else // static object

    #if defined(ATTRIB_ENVOBJ_INSTANCING)
        flat in vec3 model_scale_frag;
        flat in vec4 model_rotation_quat_frag;
        flat in vec4 color_tint_frag;

        #if defined(DETAILMAP4)
            flat in vec4 detail_scale_frag;
        #endif
    #endif

    vec3 GetInstancedModelScale(int instance_id) {
        #if defined(ATTRIB_ENVOBJ_INSTANCING)
            return model_scale_frag;
        #else
            return instances[instance_id].model_scale;
        #endif
    }

    vec4 GetInstancedModelRotationQuat(int instance_id) {
        #if defined(ATTRIB_ENVOBJ_INSTANCING)
            return model_rotation_quat_frag;
        #else
            return instances[instance_id].model_rotation_quat;
        #endif
    }

    vec4 GetInstancedColorTint(int instance_id) {
        #if defined(ATTRIB_ENVOBJ_INSTANCING)
            return color_tint_frag;
        #else
            return instances[instance_id].color_tint;
        #endif
    }

    #if defined(DETAILMAP4)
        vec4 GetInstancedDetailScale(int instance_id) {
            #if defined(ATTRIB_ENVOBJ_INSTANCING)
                return detail_scale_frag;
            #else
                return instances[instance_id].detail_scale;
            #endif
        }
    #endif

    #if defined(TANGENT)
        #if defined(USE_GEOM_SHADER)
            in mat3 tan_to_obj_fs;

            #define tan_to_obj tan_to_obj_fs
        #else
            in mat3 tan_to_obj;
        #endif
    #endif

    #if defined(USE_GEOM_SHADER)
        in vec2 frag_tex_coords_fs;

        #define frag_tex_coords frag_tex_coords_fs
    #else
        in vec2 frag_tex_coords;
    #endif

    #if !defined(NO_INSTANCE_ID)
        flat in int instance_id;
    #endif
#endif

#pragma bind_out_color
out vec4 out_color;

#if !defined(NO_VELOCITY_BUF)
    #pragma bind_out_vel
    out vec4 out_vel;
#endif  // NO_VELOCITY_BUF

// Overgrowth Online (TAA): the motion of what moves, into the scene's third attachment
// (after out_vel: location 2)
#if defined(TEMPORAL_MV) && !defined(DEPTH_ONLY) && !defined(NO_VELOCITY_BUF) && (defined(CHARACTER) || defined(ITEM) || defined(DETAIL_OBJECT))
    #define TAA_WRITES_MOTION
    in vec4 taa_clip;
    in vec4 taa_prev_clip;
    out vec4 out_mv;
#endif

// Overgrowth Online (RT): DLSS Ray Reconstruction's guides, the scene target's fourth to
// sixth attachments (after the motion: locations 3 to 5; the motion written as none of
// its own where this doesn't move): the diffuse albedo, the specular albedo, the world-
// space normal and roughness. Written where the surface is worked out; elsewhere (the sky,
// what the main path doesn't light) a grey albedo and no normal
#if defined(RR_GUIDES) && !defined(DEPTH_ONLY) && !defined(NO_VELOCITY_BUF)
    #define RR_WRITES_GUIDES
    #if !defined(TAA_WRITES_MOTION)
        out vec4 out_mv;
    #endif
    out vec4 out_rr_albedo;
    out vec4 out_rr_specular;
    out vec4 out_rr_normal;
#endif

// Overgrowth Online (RT): the thin G-buffer, the scene target's fourth and fifth (locations 3 and 4): what mirror_pass.glsl traces reflections
// from once all that is solid is drawn. Water and what is seen through trace their own here
#if defined(MIRROR_GUIDES) && !defined(DEPTH_ONLY) && !defined(NO_VELOCITY_BUF) && !defined(WATER) && !defined(ALPHA)
    #define MIRROR_WRITES
    #if !defined(TAA_WRITES_MOTION)
        out vec4 out_mv;
    #endif
    out vec4 out_mirror_normal;
    out vec4 out_mirror_share;
#endif

#define shadow_tex_coords tc1
#define tc0 frag_tex_coords

//#if defined(PARTICLE)

#if defined(SKY) && defined(YCOCG_SRGB)
    vec3 YCOCGtoRGB(in vec4 YCoCg) {
        float Co = YCoCg.r - 0.5;
        float Cg = YCoCg.g - 0.5;
        float Y  = YCoCg.a;

        float t = Y - Cg * 0.5;
        float g = Cg + t;
        float b = t - Co * 0.5;
        float r = b + Co;

        r = max(0.0,min(1.0,r));
        g = max(0.0,min(1.0,g));
        b = max(0.0,min(1.0,b));

        return vec3(r,g,b);
    }
#endif

// Overgrowth Online (GL 4.6 stage 4a): reversed-Z, depth = near / distance (the
// infinite projection: 1 at the near plane, 0 at infinity)
float LinearizeDepth(float z) {
    float n = 0.1; // camera z near
    if(z <= 0.0){
        return 99999999.0;
    }
    return n / z;
}


float UnLinearizeDepth(float result) {
    float n = 0.1; // camera z near
    return n / result;
}
//#endif
//#endif

#if defined(TEST_CLOUDS_2)
    const float cloud_speed = 0.1;
#endif

// Overgrowth Online (#NATURAL): distance as real air shows it. Blue light is scattered into the view first and red last,
// so far hills turn blue and keep their darks; a kilometre here stands for a few
#if defined(NATURAL) && !defined(DEPTH_ONLY)
    #include "night_air.glsl"
    #include "weather_air.glsl"
    #include "sky_seen.glsl"

    // The light in the shade: less than the sky looks, so the sun is about five times the shade (docs_photoreal_notes.md); a part of it straight
    // from the sky overhead, as outdoors, where a clear day's open shade is some 8000 K against the sun's 5400 (light bounced off rock and earth
    // alone made it as warm as the sunny side). Blue under a clear sky, grey under a closed one, next to nothing by night
    const float NATURAL_SHADE = 0.90, NATURAL_SKYLIGHT = 0.38;

    // How much of a night it is, by how dark the sky is overhead
    float NaturalNight(samplerCube sky) {
        return 1.0 - smoothstep(0.006, 0.020, dot(textureLod(sky, vec3(0.0, 1.0, 0.0), 5.0).xyz, vec3(0.2126, 0.7152, 0.0722)));
    }

    // The sky as water shows it
    vec3 NaturalReflection(vec3 dir, float lod, samplerCube sky) {
        dir = normalize(vec3(dir.x, max(dir.y, 0.02), dir.z));  // (never the land's flat picture under it)
        float night = NaturalNight(sky);
        return NightAir(sky_seen_among(textureLod(sky, dir, lod).xyz, dir.y, ws_light.y * (1.0 - night)), dir.y, night) + kFlashTint * (weather_flash.w * 0.5);
    }

    vec3 NaturalHaze(vec3 color, vec3 relative, samplerCube sky) {
        float far = length(relative);
        vec3 way = relative / max(far, 0.001);
        vec3 air = textureLod(sky, normalize(vec3(way.x, max(way.y, 0.0) + 0.12, way.z)), 3.0).xyz * vec3(0.62, 0.73, 0.88);  // (a white horizon has pale hills before it, blue all the same)
        // (by night no brighter than the sky behind it: known by how dark it is overhead)
        air = NightAir(air, 0.0, NaturalNight(sky));
        float all = far;
        far = far * far / (far + 500.0);  // (next to none nearby: woods across a meadow keep their black)
        vec3 through = exp(-vec3(0.00024, 0.00032, 0.00048) * far);
        color = color * through + air * (1.0 - through);
        if (weather_bow.w > 0.0 && all > 1100.0) {
            color += rainbow(way, ws_light) * weather_bow.rgb * (weather_bow.w * gone_shower(world_vert - relative, way, all, weather_wind.zw));
        }
        if (weather_fog.x > 0.0) {
            vec3 from = world_vert - relative;
            #if defined(LIVE_CLOUD_SHADOWS)
                if (weather_volume.z > 0.0) {
                    vec4 cells = fog_before(tex30, gl_FragCoord.xy * weather_volume.xy, all);
                    if (all <= kFogFar) {
                        return color * cells.a + cells.rgb;
                    }
                    // (past its cells: the plain fog behind what they have)
                    float rest = exp(-fog_thick(weather_fog, weather_wind.zw, from + way * kFogFar, way, all - kFogFar));
                    vec3 over = textureLod(sky, vec3(0.0, 1.0, 0.0), 5.0).xyz * 0.7 + 0.3 * textureLod(sky, normalize(vec3(way.x, 0.25, way.z)), 4.0).xyz;
                    over = fog_light(NightAir(over, 0.0, NaturalNight(sky)), weather_bow.rgb * weather_fog.w, dot(way, ws_light), weather_flash.w);
                    return (color * rest + over * (1.0 - rest)) * cells.a + cells.rgb;
                }
            #endif
            float left = exp(-fog_thick(weather_fog, weather_wind.zw, from, way, all));
            vec3 above = textureLod(sky, vec3(0.0, 1.0, 0.0), 5.0).xyz * 0.7 + 0.3 * textureLod(sky, normalize(vec3(way.x, 0.25, way.z)), 4.0).xyz;
            color = color * left + fog_light(NightAir(above, 0.0, NaturalNight(sky)), weather_bow.rgb * weather_fog.w, dot(way, ws_light), weather_flash.w) * (1.0 - left);
        }
        return color;
    }

    // Lightning, as the land has it: mostly from all of the cloud over it, so as open as the sky's light finds a place; `ambient`: that light there
    vec3 NaturalFlash(vec3 n, vec3 ambient, samplerCube sky) {
        const vec3 kLuma = vec3(0.2126, 0.7152, 0.0722);
        float open = dot(ambient, kLuma) / max(dot(textureLod(sky, vec3(0.0, 1.0, 0.0), 5.0).xyz, kLuma), 0.00001);
        return kFlashTint * (weather_flash.w * clamp(open, 0.12, 1.0) * (0.72 + 0.45 * dot(n, weather_flash.xyz)));
    }
#endif

#if defined(SKY)

    vec2 star_hash( vec2 p ) {
        return -1.0 + 2.0*hash01(p);  // (object_frag150.glsl: an integer hash)
    }

    float star_noise( in vec2 p ) {
        const float K1 = 0.366025404; // (sqrt(3)-1)/2;
        const float K2 = 0.211324865; // (3-sqrt(3))/6;
        vec2 i = floor(p + (p.x+p.y)*K1);
        vec2 a = p - i + (i.x+i.y)*K2;
        vec2 o = (a.x>a.y) ? vec2(1.0,0.0) : vec2(0.0,1.0); //vec2 of = 0.5 + 0.5*vec2(sign(a.x-a.y), sign(a.y-a.x));
        vec2 b = a - o + K2;
        vec2 c = a - 1.0 + 2.0*K2;
        vec3 h = max(0.5-vec3(dot(a,a), dot(b,b), dot(c,c) ), 0.0 );
        vec3 n = h*h*h*h*vec3( dot(a,star_hash(i+0.0)), dot(b,star_hash(i+o)), dot(c,star_hash(i+1.0)));
        return dot(n, vec3(70.0));
    }

    #if defined(TEST_CLOUDS_2)
        // From drift on shadertoy - https://www.shadertoy.com/view/4tdSWr
        const float cloudscale = 1.1;
        const float speed = cloud_speed*0.1;
        const float clouddark = 0.5;
        const float cloudlight = 0.3;
        const vec3 cloudtint = vec3(1.1, 1.1, 0.9);

        #if defined(MORECLOUDS)
            const float cloudcover = 0.8;
        #else
            const float cloudcover = 0.2;
        #endif

        const float cloudalpha = 8.0;
        const float skytint = 0.5;
        const vec3 skycolour1 = vec3(0.2, 0.4, 0.6);
        const vec3 skycolour2 = vec3(0.4, 0.7, 1.0);

        const mat2 m = mat2( 1.6,  1.2, -1.2,  1.6 );

        vec2 clouds_hash( vec2 p ) {
            return -1.0 + 2.0*hash01(p);  // (object_frag150.glsl: an integer hash)
        }

        float clouds_noise( in vec2 p ) {
            const float K1 = 0.366025404; // (sqrt(3)-1)/2;
            const float K2 = 0.211324865; // (3-sqrt(3))/6;
            vec2 i = floor(p + (p.x+p.y)*K1);
            vec2 a = p - i + (i.x+i.y)*K2;
            vec2 o = (a.x>a.y) ? vec2(1.0,0.0) : vec2(0.0,1.0); //vec2 of = 0.5 + 0.5*vec2(sign(a.x-a.y), sign(a.y-a.x));
            vec2 b = a - o + K2;
            vec2 c = a - 1.0 + 2.0*K2;
            vec3 h = max(0.5-vec3(dot(a,a), dot(b,b), dot(c,c) ), 0.0 );
            vec3 n = h*h*h*h*vec3( dot(a,clouds_hash(i+0.0)), dot(b,clouds_hash(i+o)), dot(c,clouds_hash(i+1.0)));
            return dot(n, vec3(70.0));
        }

        float clouds_fbm(vec2 n) {
            float total = 0.0, amplitude = 0.1;

            for (int i = 0; i < 7; i++) {
                total += clouds_noise(n) * amplitude;
                n = m * n;
                amplitude *= 0.4;
            }

            return total;
        }
    #endif

#endif  // ^ defined(SKY)

#if !defined(DEPTH_ONLY)
    void CalculateLightContribParticle(inout vec3 diffuse_color, vec3 world_vert, uint light_val) {
        // number of lights in current cluster
        uint light_count = (light_val >> COUNT_BITS) & COUNT_MASK;

        // index into cluster_lights
        uint first_light_index = light_val & INDEX_MASK;

        // light list data is immediately after cluster lookup data
        uint num_clusters = grid_size.x * grid_size.y * grid_size.z;
        first_light_index = first_light_index + uint(light_cluster_data_offset);

        // debug option, uncomment to visualize clusters
        //out_color = vec3(min(light_count, 63u) / 63.0);
        //out_color = vec3(g.z / grid_size.z);

        for (uint i = 0u; i < light_count; i++) {
            uint light_index = texelFetch(cluster_buffer, int(first_light_index + i)).x;

            PointLightData l = FetchPointLight(light_index);

            vec3 to_light = l.pos - world_vert;
            // TODO: inverse square falloff
            // TODO: real light equation
            float dist = length(to_light);
            float falloff = max(0.0, (1.0 / dist / dist) * (1.0 - dist / l.radius));

            falloff = min(0.5, falloff);
            diffuse_color += falloff * l.color * 0.5;
        }
    }
#endif // ^ !defined(DEPTH_ONLY)

#if !defined(DETAIL_OBJECT) && !defined(DEPTH_ONLY) && !defined(SKY) && !defined(GPU_PARTICLE_FIELD)
    vec3 LookupSphereReflectionPos(vec3 world_vert, vec3 spec_map_vec, int which) {
        //vec3 sphere_pos = world_vert - reflection_capture_pos[which];
        //sphere_pos /= reflection_capture_scale[which];
        vec3 sphere_pos = (reflection_capture_matrix_inverse[which] * vec4(world_vert, 1.0)).xyz;

        if(length(sphere_pos) > 1.0){
            return spec_map_vec;
        }

        // Ray trace reflection in sphere
        float test = (2 * dot(sphere_pos, spec_map_vec)) * (2 * dot(sphere_pos, spec_map_vec)) - 4 * (dot(sphere_pos, sphere_pos)-1.0) * dot(spec_map_vec, spec_map_vec);
        test = 0.5 * pow(test, 0.5);
        test = test - dot(spec_map_vec, sphere_pos);
        test = test / dot(spec_map_vec, spec_map_vec);
        return sphere_pos + spec_map_vec * test;

        /*
        // Brute force approach
        float t = 0.0;

        for(int i=0; i<100; ++i){
            t += 0.02;
            vec3 test_point = (sphere_pos + spec_map_vec * t);

            if(dot(test_point, test_point) >= 1.0){
                return sphere_pos + spec_map_vec * t;
            }
        }
        return spec_map_vec;*/
    }
#endif

const float water_speed = 0.03;

#if !defined(SKY) && !defined(GPU_PARTICLE_FIELD)
    float GetWaterHeight(vec2 pos, vec3 tint){
        float scale = 0.1 * tint[0];
        float height = 0.0;
        float uv_scale = tint[1];
        float scaled_water_speed = water_speed * uv_scale;

        #if defined(SWAMP)
            scaled_water_speed *= 0.4;
        #endif

        pos *= uv_scale;
        height = texture(tex0, pos  * 0.3 + normalize(vec2(0.0, 1.0))*time*scaled_water_speed).x;
        height += texture(tex0, pos * 0.7 + normalize(vec2(1.0, 0.0))*time*3.0*scaled_water_speed).x;
        height += texture(tex0, pos * 1.1 + normalize(vec2(-1.0, 0.0))*time*5.0*scaled_water_speed).x;
        height += texture(tex0, pos * 0.6 + normalize(vec2(-1.0, 1.0))*time*7.0*scaled_water_speed).x;
        height *= scale;

        //height += texture(tex0, pos * 0.3 + normalize(vec2(1.0, 0.0))*time*water_speed * pow(0.3, 0.5)).x * scale / 0.3;
        //height += texture(tex0, pos * 0.1 + normalize(vec2(-1.0, 0.0))*time*water_speed * pow(0.1, 0.5)).x * scale / 0.1;
        //height += texture(tex0, pos * 0.05 + normalize(vec2(-1.0, 1.0))*time*water_speed * pow(0.05, 0.5)).x * scale / 0.05;

        /*
        height += sin(pos.x * 11.0 + time * water_speed) * scale;
        height += sin(pos.y * 3.0 + time * water_speed) * scale * 2.0;
        height += sin(dot(pos, normalize(vec2(1,1))) * 7.0 + time * water_speed) * scale;
        height += sin(dot(pos, normalize(vec2(1,-1))) * 13.0 + time * water_speed) * scale * 0.9;
        height += sin(dot(pos, normalize(vec2(-1,-1))) * 29.0 + time * water_speed) * scale * 0.5;
        height += sin(dot(pos, normalize(vec2(-1,-0.1))) * 43.0 + time * water_speed) * scale * 0.4;
        height += sin(dot(pos, normalize(vec2(1,-0.1))) * 51.0 + time * water_speed) * scale * 0.4;*/

        return height;
    }

    #if defined(BROOK)
        // Overgrowth Online: a brook is one surface with its own coordinates, metres across it (x) and up along it (y). A pattern
        // laid in them flows down; its speed differs from place to place, so it is carried for a while and begun anew, two
        // of them in turn, or it would be drawn out without end
        const float kBrookCarry = 1.7;

        vec4 BrookFlow(sampler2D pattern, vec2 at, vec2 scale, float speed, float lod) {
            float turn = time / kBrookCarry;
            float a = fract(turn), b = fract(turn + 0.5);
            vec2 from_a = vec2(0.37, 0.61) * floor(turn), from_b = vec2(0.53, 0.29) * floor(turn + 0.5);
            return mix(textureLod(pattern, (at + vec2(0.0, speed * kBrookCarry * a)) * scale + from_a, lod),
                       textureLod(pattern, (at + vec2(0.0, speed * kBrookCarry * b)) * scale + from_b, lod), abs(a * 2.0 - 1.0));
        }

        float BrookHeight(vec2 at, float speed, float rough, float lod) {
            return (BrookFlow(tex0, at, vec2(0.55, 0.24), speed, lod).x * 0.085 + BrookFlow(tex0, at, vec2(1.5, 0.8), speed * 1.25, lod).x * 0.030) * rough;
        }
    #endif
#endif

void ClampCoord(inout vec2 coord, float lod){
    float threshold = 1.0 / (256.0 / pow(2.0, lod+1.0));
    coord[0] = min(coord[0], 1.0 - threshold);
    coord[0] = max(coord[0], threshold);
    coord[1] = min(coord[1], 1.0 - threshold);
    coord[1] = max(coord[1], threshold);
}

vec2 LookupFauxCubemap(vec3 vec, float lod) {
    vec2 coord;

    if(vec.x > abs(vec.y) && vec.x > abs(vec.z)){
        vec3 hit_point = vec3(1.0, vec.y / vec.x, vec.z / vec.x);
        coord = vec2(hit_point.z, hit_point.y) * -0.5 + vec2(0.5);
        ClampCoord(coord, lod);
    }

    if(vec.z > abs(vec.y) && vec.z > abs(vec.x)){
        vec3 hit_point = vec3(1.0, vec.y / vec.z, vec.x / vec.z);
        coord = vec2(hit_point.z*-1.0, hit_point.y) * -0.5 + vec2(0.5);
        ClampCoord(coord, lod);
        coord += vec2(4.0, 0.0);
    }

    if(vec.x < -abs(vec.y) && vec.x < -abs(vec.z)){
        vec3 hit_point = vec3(1.0, vec.y / vec.x, vec.z / vec.x);
        coord = vec2(hit_point.z*-1.0, hit_point.y) * 0.5 + vec2(0.5);
        ClampCoord(coord, lod);
        coord += vec2(1.0, 0.0);
    }

    if(vec.z < -abs(vec.y) && vec.z < -abs(vec.x)){
        vec3 hit_point = vec3(1.0, vec.y / vec.z, vec.x / vec.z);
        coord = vec2(hit_point.z, hit_point.y) * 0.5 + vec2(0.5);
        ClampCoord(coord, lod);
        coord += vec2(5.0, 0.0);
    }

    if(vec.y < -abs(vec.z) && vec.y < -abs(vec.x)){
        vec3 hit_point = vec3(1.0, vec.z / vec.y, vec.x / vec.y);
        coord = vec2(-hit_point.z, hit_point.y) * 0.5 + vec2(0.5);
        ClampCoord(coord, lod);
        coord += vec2(3.0, 0.0);
    }

    if(vec.y > abs(vec.z) && vec.y > abs(vec.x)){
        vec3 hit_point = vec3(1.0, vec.z / vec.y, vec.x / vec.y);
        coord = vec2(hit_point.z, hit_point.y) * 0.5 + vec2(0.5);
        ClampCoord(coord, lod);
        coord += vec2(2.0, 0.0);
    }

    coord.x /= 6.0;
    return coord;
}

#if !defined(DEPTH_ONLY)
    #if defined(CAN_USE_3D_TEX) && !defined(DETAIL_OBJECT) && !defined(SKY) && !defined(GPU_PARTICLE_FIELD)
        bool Query3DTexture(inout vec3 ambient_color, vec3 pos, vec3 normal) {
            bool use_3d_tex = false;
            vec3 ambient_cube_color[6];

            for(int i=0; i<6; ++i){
                ambient_cube_color[i] = vec3(0.0);
            }

            for(int i=0; i<light_volume_num; ++i){
                //vec3 temp = (world_vert - reflection_capture_pos[i]) / reflection_capture_scale[i];
                vec3 temp = (light_volume_matrix_inverse[i] * vec4(pos, 1.0)).xyz;
                vec3 scale_vec = (light_volume_matrix[i] * vec4(1.0, 1.0, 1.0, 0.0)).xyz;
                float scale = dot(scale_vec, scale_vec);
                float val = dot(temp, temp);

                if(temp[0] <= 1.0 && temp[0] >= -1.0 &&
                        temp[1] <= 1.0 && temp[1] >= -1.0 &&
                        temp[2] <= 1.0 && temp[2] >= -1.0) {
                    vec3 tex_3d = temp * 0.5 + vec3(0.5);
                    vec4 test = texture(tex16, vec3((tex_3d[0] + 0)/ 6.0, tex_3d[1], tex_3d[2]));

                    if(test.a >= 1.0){
                        for(int j=1; j<6; ++j){
                            ambient_cube_color[j] = texture(tex16, vec3((tex_3d[0] + j)/ 6.0, tex_3d[1], tex_3d[2])).xyz;
                        }

                        ambient_cube_color[0] = test.xyz;
                        ambient_color = SampleAmbientCube(ambient_cube_color, normal);
                        use_3d_tex = true;
                    }

                    //out_color.xyz = world_vert * 0.01;
                }
            }

            return use_3d_tex;
        }
    #endif

    #if !defined(SKY) && !defined(GPU_PARTICLE_FIELD)
        vec3 GetAmbientColor(vec3 world_vert, vec3 ws_normal) {
            vec3 ambient_color = vec3(0.0);

            #if defined(CAN_USE_3D_TEX) && !defined(DETAIL_OBJECT)
                bool use_3d_tex = Query3DTexture(ambient_color, world_vert, ws_normal);
            #else
                bool use_3d_tex = false;
            #endif

            if(!use_3d_tex){
                bool use_amb_cube = false;
                vec3 ambient_cube_color[6];

                for(int i=0; i<6; ++i){
                    ambient_cube_color[i] = vec3(0.0);
                }

                #if defined(CAN_USE_LIGHT_PROBES)
                    uint guess = 0u;
                    int grid_coord[3];
                    bool in_grid = true;

                    for(int i=0; i<3; ++i){
                        if(world_vert[i] > grid_bounds_max[i] || world_vert[i] < grid_bounds_min[i]){
                            in_grid = false;
                            break;
                        }
                    }

                    if(in_grid){
                        grid_coord[0] = int((world_vert[0] - grid_bounds_min[0]) / (grid_bounds_max[0] - grid_bounds_min[0]) * float(subdivisions_x));
                        grid_coord[1] = int((world_vert[1] - grid_bounds_min[1]) / (grid_bounds_max[1] - grid_bounds_min[1]) * float(subdivisions_y));
                        grid_coord[2] = int((world_vert[2] - grid_bounds_min[2]) / (grid_bounds_max[2] - grid_bounds_min[2]) * float(subdivisions_z));
                        int cell_id = ((grid_coord[0] * subdivisions_y) + grid_coord[1])*subdivisions_z + grid_coord[2];
                        uvec4 data = texelFetch(ambient_grid_data, cell_id/4);
                        guess = data[cell_id%4];
                        use_amb_cube = GetAmbientCube(world_vert, num_tetrahedra, ambient_color_buffer, ambient_cube_color, guess);
                    }
                #endif

                if(!use_amb_cube){
                    ambient_color = LookupCubemapSimpleLod(ws_normal, spec_cubemap, 5.0);
                } else {
                    ambient_color = SampleAmbientCube(ambient_cube_color, ws_normal);
                }
            }

            return ambient_color;
        }
    #endif

    #if !defined(DETAIL_OBJECT) && !defined(DEPTH_ONLY) && !defined(SKY) && !defined(GPU_PARTICLE_FIELD)
        vec3 LookUpReflectionShapes(sampler2DArray reflections_tex, vec3 world_vert, vec3 reflect_dir, float lod) {
            #if defined(NO_REFLECTION_CAPTURE)
                return vec3(0.0);
            #elif defined(NATURAL)
                // Overgrowth Online: the sky of now. The captures are pictures of the level as it was loaded: a sea shone at night
                return NaturalReflection(reflect_dir, lod, spec_cubemap);
            #else
                vec3 reflection_color = vec3(0.0);
                float total = 0.0;

                for(int i=0; i<reflection_capture_num; ++i){
                    //vec3 temp = (world_vert - reflection_capture_pos[i]) / reflection_capture_scale[i];
                    vec3 temp = (reflection_capture_matrix_inverse[i] * vec4(world_vert, 1.0)).xyz;
                    vec3 scale_vec = (reflection_capture_matrix[i] * vec4(1.0, 1.0, 1.0, 0.0)).xyz;
                    float scale = dot(scale_vec, scale_vec);
                    float val = dot(temp, temp);

                    if(val < 1.0){
                        vec3 lookup = LookupSphereReflectionPos(world_vert, reflect_dir, i);
                        vec2 coord = LookupFauxCubemap(lookup, lod);
                        float weight = pow((1.0 - val), 8.0);
                        weight *= 100000.0;
                        weight /= pow(scale, 2.0);
                        reflection_color.xyz += textureLod(reflections_tex, vec3(coord, i+1), lod).xyz * weight;
                        total += weight;
                    }
                }

                if(total < 0.0000001){
                    float weight = 0.00000001;
                    vec2 coord = LookupFauxCubemap(reflect_dir, lod);
                    reflection_color.xyz += textureLod(reflections_tex, vec3(coord, 0), lod).xyz * weight;
                    total += weight;
                }

                if(total > 0.0){
                    reflection_color.xyz /= total;
                }

                return reflection_color;
            #endif
        }
    #endif
#endif // ^ !defined(DEPTH_ONLY)

// From http://www.thetenthplanet.de/archives/1180
mat3 cotangent_frame( vec3 N, vec3 p, vec2 uv )
{
    // get edge vectors of the pixel triangle
    vec3 dp1 = dFdx( p );
    vec3 dp2 = dFdy( p );
    vec2 duv1 = dFdx( uv );
    vec2 duv2 = dFdy( uv );

    // solve the linear system
    vec3 dp2perp = cross( dp2, N );
    vec3 dp1perp = cross( N, dp1 );
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;

    // construct a scale-invariant frame
    float invmax = inversesqrt( max( dot(T,T), dot(B,B) ) );
    return mat3( T * invmax, B * invmax, N );
}

//#define CAN_USE_3D_TEX
//#define TEXEL_DENSITY_VIZ
//#define ALBEDO_ONLY
//#define NO_DECALS
//#define NO_DETAILMAPS

bool sphere_collision(vec3 s, vec3 c, vec3 d, float r, out vec3 intersection, out vec3 normal){
    // Calculate ray start's offset from the sphere center
    vec3 p = s - c;

    float rSquared = r * r;
    float p_d = dot(p, d);

    // The sphere is behind or surrounding the start point.
    if(p_d > 0 || dot(p, p) < rSquared) {
        return false;
    }

    // Flatten p into the plane passing through c perpendicular to the ray.
    // This gives the closest approach of the ray to the center.
    vec3 a = p - p_d * d;

    float aSquared = dot(a, a);

    // Closest approach is outside the sphere.
    if(aSquared > rSquared) {
        return false;
    }

    // Calculate distance from plane where ray enters/exits the sphere.
    float h = sqrt(rSquared - aSquared);

    // Calculate intersection point relative to sphere center.
    vec3 i = a - h * d;

    intersection = c + i;
    normal = i/r;
    // We've taken a shortcut here to avoid a second square root.
    // Note numerical errors can make the normal have length slightly different from 1.
    // If you need higher precision, you may need to perform a conventional normalization.

    return true;
}

#if !defined(GPU_PARTICLE_FIELD)
    vec3 GetFogColorMult(){
        #if defined(RAINY) || defined(WET)
            #if defined(NO_SKY_HIGHLIGHT)
                return vec3(1.0);
            #else
                return vec3(1.0) + primary_light_color.xyz * pow((dot(normalize(world_vert-cam_pos), ws_light) + 1.0)*0.5, 4.0);
            #endif
        #elif defined(VOLCANO)
            return mix(vec3(1.0), vec3(0.2, 1.6, 3.6), max(0.0, normalize(world_vert-cam_pos).y));
        #elif defined(SWAMP) || (defined(WATERFALL_ARENA) && !defined(CAVE))
            // Rainbow should be from 40.89–42 degrees, with red on the outside
            // Double rainbow should be at angles 50-53, with blue on the outside
            vec3 dir = normalize(world_vert-cam_pos);
            float dot = dot(dir, ws_light);
            float angle = 180 - acos(dot)*180.0/3.1417;
            vec3 rainbow = vec3(0.0);

            if(angle > 39 && angle < 53 && dir.y > 0.0){
                rainbow[0] = max(0.0, 1.0-abs(angle-42));
                rainbow[1] = max(0.0, 1.0-abs(angle-41.5));
                rainbow[2] = max(0.0, 1.0-abs(angle-40.89));

                rainbow[0] += max(0.0, 1.0-abs(angle-50.8)*0.8)*0.25;
                rainbow[1] += max(0.0, 1.0-abs(angle-51.5)*0.8)*0.25;
                rainbow[2] += max(0.0, 1.0-abs(angle-52.2)*0.8)*0.25;

                rainbow *= min(1.0, distance(world_vert, cam_pos) * 0.02);

                #if defined(SWAMP)
                    rainbow *= 1.0/(cam_pos.y-kBeachLevel+1.0);
                #endif

                rainbow *=  max(0.0, dir.y) * 1.5;
            }

            #if defined(WATERFALL_ARENA)
                rainbow *= 0.5;
            #endif

            vec3 col = vec3(mix(dot + 2.0, 1.0, 0.5)) + rainbow;

            #if defined(WATERFALL_ARENA) && !defined(CAVE)
                col *= 0.15;
            #endif

            return col;
        #elif defined(WATER_HORIZON)
            return vec3(dot(normalize(world_vert-cam_pos), ws_light) + 2.0)*0.5;
        #elif defined(SWAMP)
            return vec3(dot(normalize(world_vert-cam_pos), ws_light) + 2.0);
        #elif defined(SNOW_EVERYWHERE2)
            vec3 normal = normalize(world_vert-cam_pos);
            float gradient = pow(0.5+dot(normal, ws_light)*0.5,3.0);
            vec3 color = mix(vec3(0.1,0.2,0.5), vec3(2.0,1.5,0.7)*1.3, gradient) * 0.25;
            float opac = min(1.0, max(0.0, 1.0 - normal.y));
            color = mix(vec3(0.1,0.1,0.4), color, opac);
            return color;
        #else
            return vec3(1.0);
        #endif
    }
#endif

#if defined(VOLUME_SHADOWS)
    float VolumeShadow(vec3 pos) {
        float amount = 0.0;
        int num_samples = 5;
        float random = rand(gl_FragCoord.xy);
        float total = 0.0;

        for(int i=0; i<num_samples; ++i){
            vec3 sample_vert = mix(pos, cam_pos, (i+random)/float(num_samples));
            vec3 ws_vertex = sample_vert - cam_pos;
            vec4 shadow_coords[4];
            shadow_coords[0] = shadow_matrix[0] * vec4(sample_vert, 1.0);
            shadow_coords[1] = shadow_matrix[1] * vec4(sample_vert, 1.0);
            shadow_coords[2] = shadow_matrix[2] * vec4(sample_vert, 1.0);
            shadow_coords[3] = shadow_matrix[3] * vec4(sample_vert, 1.0);
            float len = length(ws_vertex);
            float weight = 1.0;
            amount += GetCascadeShadow(shadow_sampler, shadow_coords, len) * weight;
            total += weight;
        }

        amount /= total;
        return amount;
    }
#endif

//#define SPHERE_TEST

void Caustics(float kBeachLevel, vec3 ws_normal, inout vec3 diffuse_color){
    if(world_vert.y < kBeachLevel + 2.0){ // caustics
        float mult = (kBeachLevel + 2.0 - world_vert.y) / 3.0;

        #if defined(WATERFALL_ARENA)
            mult = mult*0.3+0.3;
        #endif

        #if defined(BEACH)
            float fade_x = -71 + sin(time*0.5)*-1.5;

            if(world_vert.x < fade_x){
                mult *= max(0.0, -fade_x + 1 + world_vert.x);
            }
        #endif

        #if defined(SKY_ARK)
            vec3 pos = vec3(-97.96, 68.4, 101.8);
            mult *= max(0.0,min(1.0, 26.0 - distance(world_vert, pos)));
        #endif

        mult = mult * mult;
        mult = min(1.0, mult);
        vec3 temp = world_vert * 0.2;
        float fade = 0.4;// max(0.0, (0.5 - length(temp))*8.0)* max(0.0, fractal(temp.xz*7.0)+0.3);
        float speed = 0.2;
        float fire = abs(fractal(temp.xz*11.0+time*3.0*speed)+fractal(temp.xy*7.0-time*3.0*speed)+fractal(temp.yz*5.0-time*3.0*speed));
        float flame_amount = max(0.0, 0.5 - (fire*0.5 / pow(fade, 2.0))) * 2.0;
        flame_amount += pow(max(0.0, 0.7-fire), 2.0);

        #if defined(WATER_HORIZON)
            mult *= max(0.0, 0.2-ws_normal.y) * 2.0;
        #elif defined(BEACH)
            mult *= max(0.0, 0.2-ws_normal.y) * 3.0;
        #elif defined(SNOW_EVERYWHERE)
            mult *= min(1.0, max(0.0, 1.0-ws_normal.y)) * 1.0;
        #elif defined(SKY_ARK)
            mult *= min(1.0, max(0.0, 1.0-ws_normal.y)) * 0.5;
        #elif defined(WATERFALL_ARENA)
            mult *= min(1.0, max(0.0, 1.0-ws_normal.y)) * 0.5;
        #endif

        diffuse_color.xyz *= 1.0 + flame_amount * primary_light_color.xyz  * mult;
    }
}

#if defined(SSAO_TEST) && !defined(SKY) && !defined(PARTICLE) && !defined(GPU_PARTICLE_FIELD) && !defined(DEPTH_ONLY)
    float SSAO(vec3 ws_vertex) {
        vec4 proj_test_point = (projection_view_mat * vec4(world_vert, 1.0));
        proj_test_point /= proj_test_point.w;
        proj_test_point.xy += vec2(1.0);
        proj_test_point.xy *= 0.5;
        vec2 uv = proj_test_point.xy;
        float my_depth = LinearizeDepth(gl_FragCoord.z);
        float temp = 0.0;
        float z_threshold = 0.3 * length(ws_vertex);
        float total;
        int num_samples = 32;

        for(int i=0; i<num_samples; ++i){
            float angle = noise(gl_FragCoord.xy) + 6.28318530718 * i / float(num_samples);
            mat2 rot;
            rot[0][0] = cos(angle);
            rot[0][1] = sin(angle);
            rot[1][0] = -sin(angle);
            rot[1][1] = cos(angle);
            vec2 offset;
            float mult = 0.1;
            vec2 dims = (viewport.zw - viewport.xy);
            float aspect = 16.0/9.0;// dims[0]/dims[1];
            offset = rot * vec2(mult, 0.0);
            offset[1] *= aspect;
            float radius = pow(noise(gl_FragCoord.xy*1.3+vec2(i)), 1.0);
            vec2 sample_pos = uv + offset * radius;

            if(sample_pos[0] > 0.0 && sample_pos[0] < 1.0 && sample_pos[1] > 0.0 && sample_pos[1] < 1.0) {
                float depth = LinearizeDepth(textureLod(tex18, sample_pos, 0.0).r);
                float fade = (depth - (my_depth - z_threshold)) / z_threshold;

                if(fade > -0.99 && fade < 0.99){
                    temp += 1.0;//min(1.0, max(0.0, fade));
                }

                total += 1.0;
            }
        }

        float ssao_amplify = 2.0;
        float ssao_amount = (1.0 - temp / total + 0.2) * ssao_amplify - ssao_amplify * 0.5;
        return ssao_amount;

        if(false) {
            out_color.xyz = vec3(ssao_amount) * 0.1;
            out_color.a = 1.0;
            return 0.0;
        }
    }
#endif

float CloudShadow(vec3 pos){
    #if defined(TEST_CLOUDS_2) && !defined(DEPTH_ONLY) && !defined(CLOUDS_DO_NOT_CAST_SHADOWS)
        return max(0.0, fractal(pos.zx*0.05+vec2(0.0,time*cloud_speed))*2.0+1.0);
    #elif defined(LIVE_CLOUD_SHADOWS)
        // Overgrowth Online: the live sky's clouds (Source/Graphics/clouds.h): where the sun's beam here meets height 0
        if (cloud_shade.w <= 0.0) {
            return 1.0;
        }
        vec2 at = pos.xz - cloud_shade_at.xy * pos.y;
        vec2 off = abs(at - cloud_shade.xy - cloud_shade_at.zw) * cloud_shade.z;
        float left = mix(textureLod(tex26, (at - cloud_shade.xy) * cloud_shade.z, 0.0).r, cloud_mean, smoothstep(0.36, 0.47, max(off.x, off.y)));
        return 1.0 - (1.0 - left) * cloud_shade.w;
    #else
        return 1.0;
    #endif
}


vec3 quat_mul_vec3(vec4 q, vec3 v) {
    // Adapted from https://github.com/g-truc/glm/blob/master/glm/detail/type_quat.inl
    // Also from Fabien Giesen, according to - https://blog.molecular-matters.com/2013/05/24/a-faster-quaternion-vector-multiplication/
    vec3 quat_vector = q.xyz;
    vec3 uv = cross(quat_vector, v);
    vec3 uuv = cross(quat_vector, uv);
    return v + ((uv * q.w) + uuv) * 2;
}


// Overgrowth Online: see envobject.vert
#if defined(NATURAL) && !defined(SHADOW_CASCADE) && !defined(DETAIL_OBJECT) && !defined(TERRAIN) && !defined(CHARACTER) && !defined(ITEM) && !defined(SKY) && !defined(PARTICLE) && !defined(GPU_PARTICLE_FIELD) && !defined(WATER)
    #define LOD_FADE
#endif
#if defined(NATURAL) && defined(PLANT) && !defined(DETAIL_OBJECT)
    #define CROWN_LOD
    in float crown_there;
#endif
#ifdef LOD_FADE
    flat in vec2 lod_fade;
    uniform float lod_frame;
#endif
#if defined(CARD)
    #define CARD_LOOK
    layout(depth_less) out float gl_FragDepth;  // (never nearer than its card: reversed depth, envobject.vert)
    #include "tree_card.glsl"
    vec3 card_world;
    #define world_vert card_world  // (from here on: where the tree is, not its card)
#endif

#ifndef LAYER_TILES
    #define LAYER_TILES(i) 1.0  // (no material maps here: every ground's picture as large as the game's own)
#endif

#if defined(PBR) && !defined(DEPTH_ONLY) && !defined(ALPHA) && !defined(PLANT)
    #if defined(TERRAIN) && defined(DETAILMAP4) && !defined(DETAIL_OBJECT) && !defined(NO_DETAILMAPS)
        #define POM_GROUND
    #elif defined(INSTANCED_MESH) && !defined(DETAILMAP4) && !defined(WATER) && !defined(WATERFALL) && !defined(SCANNED_ROCK)
        #define POM_SINGLE
    #endif
#endif

#if defined(POM_GROUND) || defined(POM_SINGLE)

// Normalized depth below the original surface.
// Material alpha 1 is the top, 0 is the bottom.
float pomDepth(vec2 uv, vec2 dx, vec2 dy, vec4 w) {
#ifdef POM_GROUND
    float z = 0.0;
    for (int i = 0; i < 4; ++i) {
        if (w[i] > 0.0) {
            z += w[i] * (1.0 - textureGrad(
                tex25, vec3(uv * LAYER_TILES(i), pbr_layer_maps[i]), dx * LAYER_TILES(i), dy * LAYER_TILES(i)
            ).a);
        }
    }
    return clamp(z, 0.0, 1.0);
#else
    return 1.0 - textureGrad(tex24, uv, dx, dy).a;
#endif
}

void pomTrace(inout vec2 uv, vec2 dx, vec2 dy, vec3 px, vec3 py,
              vec3 viewRay, vec4 w, float strength,
              inout float pomSunVisibility) {

    float r2 = dot(viewRay, viewRay);
    if (r2 <= 1e-12 || r2 >= 225.0 || strength <= 0.0) return;

    // Geometric normal and derivative parallelogram area.
    vec3 a = cross(px, py);
    float a2 = dot(a, a);
    if (a2 <= max(1e-30, 1e-8 * dot(px, px) * dot(py, py))) return;

    float invArea = inversesqrt(a2);
    vec3 n = a * invArea;
    vec3 d = viewRay * inversesqrt(r2);
    float c = min(abs(dot(n, d)), 1.0);

#ifdef POM_GROUND
    // Ground is normally seen at shallow angles.
    const float H = 0.05;
    const float reach = 3.0;
    float fade = smoothstep(0.08, 0.32, c);
#else
    const float H = 0.08;
    const float reach = 1.5;
    float fade = smoothstep(0.25, 0.60, c);
#endif

    fade *= strength * (1.0 - smoothstep(10.0, 15.0, sqrt(r2)));
    if (fade <= 0.0) return;

    // Reciprocal world-space derivative basis.
    // Shared by the viewing ray and the sun ray.
    vec3 rx = cross(py, n) * invArea;
    vec3 ry = cross(n, px) * invArea;

    float sn = sqrt(max(0.0, 1.0 - c * c));
    float rayLen = H * fade / max(c, sn / reach);

    // Exact UV displacement, including scale, skew and mirroring.
    vec2 delta = (dx * dot(d, rx) + dy * dot(d, ry)) * rayLen;

    // Continuous adaptive sampling rate.
    float intervals = mix(20.0, 8.0, smoothstep(0.50, 1.0, c));

    float t = 0.0;
    float lo = 0.0, fLo = 0.0;

    // Up to 21 coarse samples, including both endpoints.
    for (int k = 0; k <= 20; ++k) {
        t = min(float(k) / intervals, 1.0);

        float f = pomDepth(uv + delta * t, dx, dy, w) - t;

        if (f == 0.0) break;

        if (f < 0.0) {
            float hi = t, fHi = f;

            // Three binary refinements of the first crossing.
            for (int j = 0; j < 3; ++j) {
                float mid = 0.5 * (lo + hi);
                float fm = pomDepth(uv + delta * mid, dx, dy, w) - mid;

                if (fm > 0.0) {
                    lo = mid;
                    fLo = fm;
                } else {
                    hi = mid;
                    fHi = fm;
                }
            }

            // Final interpolation between the signed distances.
            t = mix(lo, hi, fLo / (fLo - fHi));
            break;
        }

        lo = t;
        fLo = f;
    }

    uv += delta * t;

    // Sun self-shadow, matching the existing DETAILMAP4 object POM.
    vec3 out_n = dot(n, d) < 0.0 ? n : -n;
    vec3 to_sun = normalize(ws_light);
    float sun_up = dot(to_sun, out_n);
    float relief = rayLen * c;

    if (sun_up > 0.05 && t > 0.0 && relief > 0.0001) {
        float climb = t * relief / max(sun_up, 0.32);

        vec2 sun_uv = (dx * dot(to_sun, rx)
                     + dy * dot(to_sun, ry)) * climb;

        float shut = 0.0;

        for (int k = 1; k <= 6; ++k) {
            float along = float(k) / 6.0;

            float surface_depth = pomDepth(
                uv + sun_uv * along, dx, dy, w
            );

            float line_depth = t * (1.0 - along);

            shut = max(shut, clamp(
                (line_depth - surface_depth - 0.02) * 10.0,
                0.0, 1.0
            ));
        }

        pomSunVisibility = mix(1.0, 0.35, shut * fade);
    }
}
#endif

#include "rt_hit.glsl"  // (reflections: with all that a surface is drawn by)

#if defined(DETAIL_OBJECT) && defined(RT_LIGHTING) && !defined(DEPTH_ONLY)
// The light traced (tex21) on the ground at `clip`, from a blade's pixel at `ndc`; g 0: off the picture, or something else is seen there
// (`within`: how far off in depth it may lie, a share of its distance, and a hand's width more)
vec4 RtGrassGround(vec4 clip, vec2 ndc, float rows, float within, out ivec2 px) {
    px = ivec2(gl_FragCoord.xy);
    if (clip.w <= 0.0) {
        return vec4(0.0);
    }
    vec3 at = clip.xyz / clip.w;
    vec2 size = vec2(textureSize(tex21, 0));
    px = ivec2(gl_FragCoord.xy + (at.xy - ndc) * vec2(0.5, 0.5 * rows) * size);
    if (any(lessThan(px, ivec2(0))) || any(greaterThanEqual(px, ivec2(size)))) {
        return vec4(0.0);
    }
    vec4 there = texelFetch(tex21, px, 0);
    return abs(there.g - at.z) <= (within + 0.12 / clip.w) * at.z ? there : vec4(0.0);
}

// The light traced about where the sun's ray through a plant's pixel meets the ground, and toward its foot, the mean of what is seen there, each
// the more the nearer it is to its place: x the sun without the plants (rt_shadow.comp's PackLights), y the AO, z how much was seen; the GI's two
vec3 RtGrassAbout(vec4 foot, vec4 sun, vec2 ndc, float rows, out vec4 sh0, out vec4 sh1) {
    vec2 size = vec2(textureSize(tex21, 0));
    vec3 sum = vec3(0.0);
    sh0 = vec4(0.0);
    sh1 = vec4(0.0);
    float sh_sum = 0.0;
    // (24 with all three pictures each were 1.5 to 2 ms at 1440p with a fern before the camera: 12, the GI of every other)
    for (int i = 0; i < 12; ++i) {
        float way = 1.0 - float(i / 3) * 0.25;
        vec4 clip = sun.w > 0.0 ? mix(foot, sun, way) : foot;
        if (clip.w <= 0.0) {
            continue;
        }
        // (a hand's width round, more than the blades are wide)
        float a = float(i) * 2.39996323, r = 0.12 * sqrt((float(i % 3) + 0.5) / 3.0) * size.y * 0.7 / clip.w;
        vec3 at = clip.xyz / clip.w;
        ivec2 px = ivec2(gl_FragCoord.xy + (at.xy - ndc) * vec2(0.5, 0.5 * rows) * size + vec2(cos(a), sin(a)) * r);
        if (any(lessThan(px, ivec2(0))) || any(greaterThanEqual(px, ivec2(size)))) {
            continue;
        }
        vec4 there = texelFetch(tex21, px, 0);
        if (there.g <= 0.0) {
            continue;
        }
        float off = clip.w * (1.0 - at.z / there.g) / (0.30 + 0.02 * clip.w);  // (metres nearer or further than its place)
        float w = exp(-off * off) * (0.15 + 0.85 * way * way);
        sum += vec3(floor(there.a * 0.5), mod(there.b, 256.0), 1.0) * w;
        #if defined(RT_GI)
            if ((i & 1) == 0 || sh_sum == 0.0) {
                sh0 += texelFetch(tex22, px, 0) * w;
                sh1 += texelFetch(tex23, px, 0) * w;
                sh_sum += w;
            }
        #endif
    }
    if (sum.z <= 0.01) {
        return vec3(0.0);
    }
    sh0 /= max(sh_sum, 1e-6);
    sh1 /= max(sh_sum, 1e-6);
    return vec3(sum.xy / (sum.z * 255.0), sum.z);
}
#endif

#if defined(MIRROR_PASS)
    #include "mirror_pass.glsl"
#else
void main() {
    float pomSunVisibility = 1.0;  // (Overgrowth Online: the sun inside parallax relief, 1 unshadowed)

    #if defined(TERRAIN) && !defined(DETAIL_OBJECT)
        // The warped terrain-wide maps remain anchored.
        vec2 test_offset =
            (texture(warp_tex, frag_tex_coords.xy * 200.0).xy - 0.5) * 0.001;

        vec2 base_tex_coords = frag_tex_coords.xy + test_offset;

        #if defined(DETAILMAP4) && !defined(DEPTH_ONLY)
            // The repeating ground textures have their own UV mapping.
            vec2 detail_coords = frag_tex_coords.zw;

            #ifdef NATURAL
                detail_coords *= 1.9;
            #endif

            vec2 pomDx = dFdx(base_tex_coords);
            vec2 pomDy = dFdy(base_tex_coords);

            vec2 groundDx = dFdx(detail_coords);
            vec2 groundDy = dFdy(detail_coords);
        #endif

    #elif defined(POM_SINGLE) || (defined(DETAILMAP4) && !defined(DEPTH_ONLY))
        vec2 pomDx = dFdx(frag_tex_coords.xy);
        vec2 pomDy = dFdy(frag_tex_coords.xy);
    #endif

    #if defined(POM_SINGLE) || (defined(PBR) && defined(DETAILMAP4) && !defined(DEPTH_ONLY))
        vec3 pomPx = dFdx(world_vert);
        vec3 pomPy = dFdy(world_vert);
    #endif

    #if defined(INVISIBLE) && !defined(COLLISION)
        discard;
    #endif
    #if defined(CARD)
        #if defined(LOD_FADE)
            CardSeen card = CardLook(lod_frame);
        #else
            CardSeen card = CardLook(0.0);
        #endif
        card_world = card.world;
        {
            float card_depth = UnLinearizeDepth((projection_view_mat * vec4(card.world, 1.0)).w);
            #if !defined(DEPTH_ONLY)
                card_depth *= 1.00001;  // (nearer than its prepass by a hair: reversed depth)
            #endif
            gl_FragDepth = min(card_depth, gl_FragCoord.z);
        }
    #endif
    #ifdef LOD_FADE
        bool lod_gone = false;  // (discarded only once the colour map is read, below)
        if (lod_fade.x < 1.0 || lod_fade.y > 0.0) {
            // (Jimenez' gradient noise: even at every share, and another each frame for the temporal pass to average)
            vec2 at = gl_FragCoord.xy + 5.588238 * lod_frame;
            float here = fract(52.9829189 * fract(dot(at, vec2(0.06711056, 0.00583715))));
            lod_gone = here >= lod_fade.x || here < lod_fade.y;
        }
    #endif
    #if defined(TAA_WRITES_MOTION) && defined(DETAIL_OBJECT)
        // (Overgrowth Online: grass in the wind; w 0 for what stands still: from the depth, as all else that does)
        out_vel = vec4(0.0);
        #if defined(PLANT)
            out_mv = vec4((taa_clip.xy / taa_clip.w - taa_prev_clip.xy / taa_prev_clip.w) * 0.5, 0.0, 1.0);
        #else
            out_mv = vec4(0.0);
        #endif
    #endif
    #if defined(RR_WRITES_GUIDES)
        // (Overgrowth Online RT: Ray Reconstruction's guides where nothing below sets them)
        #if !defined(TAA_WRITES_MOTION)
            out_mv = vec4(0.0);
        #endif
        out_rr_albedo = vec4(0.5, 0.5, 0.5, 0.0);
        out_rr_specular = vec4(0.0);
        out_rr_normal = vec4(0.0);
    #endif
    #if defined(MIRROR_WRITES)
        #if !defined(TAA_WRITES_MOTION)
            out_mv = vec4(0.0);
        #endif
        out_mirror_normal = vec4(0.0);
        out_mirror_share = vec4(0.0);
    #endif

    /*{
    vec3 world_dx = dFdx(world_vert);
    vec3 world_dy = dFdy(world_vert);
    vec3 ws_normal = normalize(cross(world_dx, world_dy));
    out_color.xyz = ws_normal;
    //out_color.xyz = vec3(gl_PrimitiveID%256/255.0);
    out_color.a = 1.0;
    return;
    }*/

    #if defined(SPHERE_TEST)
        #if !defined(DEPTH_ONLY)
            {
                vec3 normal, intersection;
                vec3 sphere_pos = vec3(0.0);
                float sphere_radius = 1.0;

                if(sphere_collision(cam_pos, sphere_pos, normalize(world_vert-cam_pos), sphere_radius, intersection, normal)){
                    if(distance(cam_pos, intersection) < distance(cam_pos, world_vert)){
                        out_color = vec4((normal*0.5+vec3(0.5)), 1.0);

                        return;
                    }
                } else if(distance(cam_pos, sphere_pos) < sphere_radius){
                    vec3 normal = normalize(cam_pos - sphere_pos);
                    out_color = vec4((normal*0.5+vec3(0.5)), 1.0);

                    return;
                }
            }
        #endif
    #endif

    // Switch for GPU_PARTICLE_FIELD, SKY, or in-scene objects
    // Non-GPU particle field is handled in the in-scene objects section

    #if defined(GPU_PARTICLE_FIELD)

        #if defined(GPU_PARTICLE_FIELD_OCCLUSION)
            #if !defined(DEPTH_ONLY)
            {
                #if !defined(NO_DECALS)
                    vec4 ndcPos;
                    ndcPos.xy = ((2.0 * gl_FragCoord.xy) - (2.0 * viewport.xy)) / (viewport.zw) - 1;
                    ndcPos.z = gl_FragCoord.z; // (clip z is [0, 1]: reversed-Z, stage 4a)
                    ndcPos.w = 1.0;

                    vec4 clipPos = ndcPos / gl_FragCoord.w;
                    vec4 eyePos = inv_proj_mat * clipPos;

                    float zVal = ZCLUSTERFUNC(eyePos.z);

                    zVal = max(0u, min(zVal, grid_size.z - 1u));

                    uvec3 g = uvec3(uvec2(gl_FragCoord.xy) / cluster_width, zVal);
                    uint decal_cluster_index = NUM_GRID_COMPONENTS * ((g.y * grid_size.x + g.x) * grid_size.z + g.z);
                    uint decal_val = texelFetch(cluster_buffer, int(decal_cluster_index)).x;

                    // number of decals in current cluster
                    uint decal_count = (decal_val >> COUNT_BITS) & COUNT_MASK;

                    // index into cluster_decals
                    uint first_decal_index = decal_val & INDEX_MASK;

                    // decal list data is immediately after cluster lookup data
                    uint num_clusters = grid_size.x * grid_size.y * grid_size.z;
                    first_decal_index = first_decal_index + 2u * num_clusters;

                    for (uint i = 0u; i < decal_count; ++i) {
                        // texelFetch takes int
                        uint decal_index = texelFetch(cluster_buffer, int(first_decal_index + i)).x;

                        DecalData decal;
                        vec4 decal_temp  = texelFetch(light_decal_data_buffer, int(DECAL_SIZE_VEC4 * decal_index + 0u));
                        decal.scale      = decal_temp.xyz;
                        decal.rotation   = texelFetch(light_decal_data_buffer, int(DECAL_SIZE_VEC4 * decal_index + 1u));
                        decal.position   = texelFetch(light_decal_data_buffer, int(DECAL_SIZE_VEC4 * decal_index + 2u)).xyz;

                        decal.tint = texelFetch(light_decal_data_buffer, int(DECAL_SIZE_VEC4 * decal_index + 3u));

                        // We omit scale component because we want to keep normal unit length
                        // We omit translation component because normal
                        mat3 rotation_mat = mat_from_quat(decal.rotation);

                        vec3 inv_scale = vec3(1.0f) / decal.scale;
                        mat3 inv_rotation_mat = transpose(rotation_mat);
                        vec3 temp = (inv_rotation_mat * (world_vert - decal.position)) * inv_scale;

                        if(abs(temp[0]) < 0.5 && abs(temp[1]) < 0.5 && abs(temp[2]) < 0.5) {
                            int type = int(decal.tint[3]);

                            if(type == decalUnderwater) {
                                discard;
                            }
                        }
                    }
                #endif
            }
            #endif
        #endif

        //#define ASH
        //#define RAIN
        #if defined(ASH) || defined(SANDSTORM) || (defined(SNOW) && defined(MED))
            int type = instance_id%83;
        #endif

        float disp_alpha = max(0.0, 0.5-distance(tex_coord, vec2(0.5)))*2.0;
        float fade_dist = 2.0;
        out_color = vec4(1.0,1.0,1.0,alpha);
        float dist = distance(world_vert, cam_pos);

        #if defined(ASH)
            if(type >= 1 && type < 3){
                out_color.xyz = vec3(0.0);
                out_color.a = min(1.0, out_color.a);
            } else if (type == 0){
                out_color.xyz = vec3(2.0,0.0,0.0);

                if(out_color.a > 1.0){
                    out_color.xyz *= out_color.a;
                    out_color.a = 1.0;
                }
            } else {
                out_color.xyz = vec3(0.0,0.0,0.0);
                float height = world_vert.y + 22;
                float volcano_lit = pow(max(0.0, (1.0-height*0.1)), 4.0);
                out_color.xyz += vec3(0.5,0.1,0.0)*volcano_lit;
                fade_dist = 10.0;
            }
        #elif defined(SANDSTORM)
            if(type < 3){
                out_color.xyz = vec3(0.0);
                out_color.a = min(1.0, out_color.a);
            } else {
                out_color.xyz = vec3(0.2,0.15,0.1);
                fade_dist = 10.0;
            }
        #elif defined(RAIN)
            out_color.xyz *= (vec3(0.5) + primary_light_color.xyz) * 0.5 * mix(0.5,1.0,(instance_id%83)/83.0);
        #elif defined(FIREFLY)
            float lit = max(0.0, sin(time*(0.5+instance_id%89*0.01) + instance_id)*40.0-39);
            out_color.xyz = mix(vec3(0.0), vec3(2.0, 1.0, 0.0), lit);
        #else
            #if defined(SNOW) && defined(MED)
                if(type == 10) {
                    out_color.a = mix(out_color.a, 0.0, min(1.0, (dist-10)/6.0));
                } else {
            #else
                if(true) {
            #endif

                vec4 shadow_coords[4];
                shadow_coords[0] = shadow_matrix[0] * vec4(world_vert, 1.0);
                shadow_coords[1] = shadow_matrix[1] * vec4(world_vert, 1.0);
                shadow_coords[2] = shadow_matrix[2] * vec4(world_vert, 1.0);
                shadow_coords[3] = shadow_matrix[3] * vec4(world_vert, 1.0);
                float shadow = GetCascadeShadow(shadow_sampler, shadow_coords, distance(cam_pos,world_vert));
                shadow *= CloudShadow(world_vert);
                out_color.xyz *= mix(0.2,1.0,shadow);
            }

            #if defined(BUGS)
                out_color.xyz *= mix(0.05,0.2,(instance_id%83)/83.0);
            #endif
        #endif

        if(dist < fade_dist){
            disp_alpha *= dist/fade_dist;
        }

        #if defined(RAIN)
            vec3 up = vec3(0,1,0);
            vec3 dir = (world_vert.xyz - cam_pos) / dist;
            vec3 right = cross(dir, up);
            up = cross(dir, right);
            #if !defined(GPU_PARTICLE_FIELD_SIMPLE)
                out_color.xyz = LookupCubemapSimpleLod(normalize(world_vert.xyz - cam_pos)+right*(tex_coord[0]-0.5)*2.0+up*(tex_coord[1]-0.5)*2.0, tex3, 0.0).xyz;
            #endif
            out_color.xyz *= 1.0 + primary_light_color.x * 2.0 * max(0.0, (dot(dir, ws_light)*0.5+0.5))*max(0.0, dir.y+0.1);
            #if defined(GPU_PARTICLE_FIELD_SIMPLE)
                out_color.a *= 0.1;
            #endif
        #endif

        //out_color.xyz = vec3(tex_coord[0]-0.5);
        //out_color.a = 1.0;
        out_color.a *= disp_alpha;

        return;
    #elif defined(SKY)
        vec3 color;
        vec3 normal = normalize(world_vert - cam_pos);

        #if defined(YCOCG_SRGB)
            color = YCOCGtoRGB(texture(tex0,normal));
            color = pow(color,vec3(2.2));
        #else
            color = texture(tex0,normal).xyz;
        #endif

        float foggy = max(0.0, min(1.0, (fog_amount - 1.0) / 2.0));

        #if defined(WATER_HORIZON)
            foggy = 0.0;
        #endif

        float fogness = mix(-1.0, 1.0, foggy);

        if(normal.y < 0.0){
            fogness = mix(fogness, 1.0, -normal.y * fog_amount / 5.0);
        }

        #if !defined(MISTY) && !defined(MISTY2) && !defined(SKY_ARK) && !defined(WATERFALL_ARENA)
            float blur = max(0.0, min(1.0, (1.0-abs(normal.y)+fogness)));
            color = mix(color, textureLod(tex1,normal, mix(pow(blur, 2.0), 1.0, fogness*0.5+0.5) * 5.0).xyz, min(1.0, blur * 4.0));
        #endif

        #if defined(NATURAL)
            vec3 above = normalize(vec3(normal.x, max(normal.y, 0.012), normal.z));
            vec4 moving = live_sky != 0 ? LiveSky(above) : vec4(0.0);
            // (past the land's edge: the horizon's own haze, not the cubemap's flat picture of the land)
            if (live_sky != 0) {
                color = moving.xyz;
            } else if (normal.y < 0.02) {
                color = texture(tex0, normalize(vec3(normal.x, 0.02, normal.z))).xyz;
            }
            if (live_sky == 0) color = sky_seen_among(color, above.y, ws_light.y);
            {
                // Highlights, for the eye alone: the land's light and the reflections keep the sky as it was computed. The sunlit
                // sides of the clouds stand out white from their shaded ones, which stay as they are; and the sun is there to be
                // seen, behind the clouds
                const vec3 kLuma = vec3(0.2126, 0.7152, 0.0722);
                float clear = live_sky != 0 ? moving.a : texture(tex0, normal).a, bright = dot(color, kLuma);
                float sunny = (1.0 - clear) * smoothstep(0.46, 0.88, bright) * smoothstep(0.02, 0.10, normal.y);
                sunny = live_sky != 0 ? 0.0 : sunny;  // (no clouds in there)
                color = mix(color, vec3(1.03, 1.0, 0.965) * bright, 0.8 * sunny) * (1.0 + 2.8 * sunny);
                float away = acos(clamp(dot(normal, normalize(ws_light)), -1.0, 1.0));
                vec3 warm = mix(vec3(1.0, 0.72, 0.42), vec3(1.0, 0.95, 0.86), smoothstep(0.05, 0.55, ws_light.y));
                float open = smoothstep(0.15, 0.9, clear), wide = length(fwidth(normal));
                if (live_sky != 0) {
                    // (the sun itself, which the light on the land may not come from: it sinks, reddens and is gone; then the moon)
                    away = acos(clamp(dot(normal, live_star.xyz), -1.0, 1.0));
                    warm = mix(vec3(1.0, 0.42, 0.16), mix(vec3(1.0, 0.72, 0.42), vec3(1.0, 0.95, 0.86), smoothstep(0.05, 0.55, live_star.y)), smoothstep(-0.01, 0.09, live_star.y))
                         * smoothstep(-0.13, 0.03, live_star.y);
                    color = NightSky(color, normal, open, wide * 0.7071);
                }
                color += warm * (60.0 * open * smoothstep(0.0125, 0.0095, away)                      // the disc
                                 + (1.7 * exp(-away * 42.0) + 0.38 * exp(-away * 7.0)) * mix(0.35, 1.0, open));  // its glow, through thin cloud too
            }
        #endif

        color.xyz *= tint;
        //vec3 tint = vec3(1.0, 0.0, 0.0);
        //color *= tint;
        out_color = vec4(color,1.0);

        #if defined(ADD_STARS)
            float star = star_noise(normal.xz/(normal.y+2.0) * 200.0+ vec2(time*0.05,0.0));
            star = max(0.0, star - 0.7);
            star = star * 100.0;
            star *= max(0.0, 1.0 - abs(star_noise(normal.xz/(normal.y+2.0) * 20.0 + vec2(time,0.0)))*1.0);

            if(out_color.b < 0.1){
                out_color.xyz += vec3(star)*0.01;
            }
        #endif

        #if defined(ADD_MOON)
            if(dot(normal, ws_light) > 0.9999){
                out_color.xyz += vec3(1.0) * 2.0;
            } else if(dot(normal, ws_light) > 0.999){
                out_color.xyz += vec3(pow((dot(normal, ws_light) - 0.9989) * 1000, 40.0))*2.0;
            }
        #endif

        #if defined(VOLCANO)
            float volcano_amount = min(1.0, max(0.0, 1.0 - normal.y));
            out_color.xyz += (textureLod(tex2,normal,5.0).xyz - out_color.xyz) * volcano_amount;
        #endif

        #if defined(MISTY) || defined(MISTY2) || defined(SKY_ARK) || defined(CAVE) || defined(RAINY) || defined(WET)
            float haze_amount = GetHazeAmount(normal * 1000.0, haze_mult);
            vec3 fog_color;
            fog_color = textureLod(tex2, normal, 3.0).xyz * GetFogColorMult();
            out_color.xyz = mix(out_color.xyz, fog_color, haze_amount);
        #endif

        #if defined(SKY_ARK)
            if(normal.y < -0.02){
                float val = 1.0 - max(0.0, min(1.0, (normal.y+0.04) / 0.02));
                out_color.xyz = mix(out_color.xyz, textureLod(tex2, normal, 0.0).xyz * vec3(1.2,1.1,1.0), val);
            }
        #endif

        #if defined(WATER_HORIZON)
            float haze_amount = 1.0;
            vec3 fog_color;
            float opac = min(1.0, pow(max(0.0,1.0-normal.y), 8.0));
            fog_color = textureLod(tex2, normal, 3.0).xyz * GetFogColorMult();

            #if defined(ALT2)
                fog_color = vec3(1.0);
            #endif

            out_color.xyz = mix(out_color.xyz, fog_color, opac);
        #endif

        #if defined(SNOW_EVERYWHERE2)
            out_color.xyz = GetFogColorMult();
        #endif

        #if defined(VOLUME_SHADOWS)
            out_color.xyz *= mix(VolumeShadow(cam_pos+normal*150.0), 1.0, 0.3);
        #endif

        #if defined(TEST_CLOUDS_2)
            vec3 temp = normalize(normal);
            vec3 normalized = temp;//vec3(temp[2], temp[1], -temp[0]);

            #if defined(CLOUDS_BELOW_HORIZON)
                vec3 plane_intersect = normalized / -(normalized.y-0.2);
            #else
                vec3 plane_intersect = normalized / (normalized.y+0.2);
            #endif

            vec2 old_uv = plane_intersect.xz;
            vec2 uv = old_uv;
            float temp_time = time * speed;

            #if defined(CLOUDS_VORTEX)
                float swirl_radius = 128.0 / 32.0;
                float swirl_angle = 32.0 / 32.0;
                float swirl_distance = length(uv);
                float swirl_time_scale = 2.0;

                if(swirl_distance < swirl_radius) {
                    float swirl_ratio = (swirl_radius - swirl_distance) / swirl_radius;
                    temp_time *= swirl_ratio * swirl_time_scale;
                    float swirl_theta = pow(swirl_ratio, 16.0) * swirl_angle * 8.0;
                    float swirl_sin_theta = sin(swirl_theta);
                    float swirl_cos_theta = cos(swirl_theta);
                    uv = old_uv = vec2(dot(uv, vec2(swirl_cos_theta, -swirl_sin_theta)), dot(uv, vec2(swirl_sin_theta, swirl_cos_theta)));
                }
            #endif

            float q = clouds_fbm(uv * cloudscale * 0.5);

            //ridged noise shape
            float r = 0.0;
            uv *= cloudscale;
            uv -= q - temp_time;
            float weight = 0.8;

            for (int i=0; i<8; i++){
                r += abs(weight*noise( uv ));
                uv = m*uv + temp_time;
                weight *= 0.7;
            }

            //noise shape
            float f = 0.0;
            uv = old_uv;
            uv *= cloudscale;
            uv -= q - temp_time;
            weight = 0.7;

            for (int i=0; i<8; i++){
                f += weight*noise( uv );
                uv = m*uv + temp_time;
                weight *= 0.6;
            }

            f *= r + f;

            //noise colour
            float c = 0.0;
            temp_time = time * speed * 2.0;

            #if defined(CLOUDS_VORTEX)
                if(swirl_distance < swirl_radius) {
                    float swirl_ratio = (swirl_radius - swirl_distance) / swirl_radius;
                    temp_time *= swirl_ratio * swirl_time_scale;
                }
            #endif

            uv = old_uv;
            uv *= cloudscale*2.0;
            uv -= q - temp_time;
            weight = 0.4;

            for (int i=0; i<7; i++){
                c += weight*noise( uv );
                uv = m*uv + temp_time;
                weight *= 0.6;
            }

            //noise ridge colour
            float c1 = 0.0;
            temp_time = time * speed * 3.0;

            #if defined(CLOUDS_VORTEX)
                if(swirl_distance < swirl_radius) {
                    float swirl_ratio = (swirl_radius - swirl_distance) / swirl_radius;
                    temp_time *= swirl_ratio * swirl_time_scale;
                }
            #endif

            uv = old_uv;
            uv *= cloudscale*3.0;
            uv -= q - temp_time;
            weight = 0.4;

            for (int i=0; i<7; i++){
                c1 += abs(weight*noise( uv ));
                uv = m*uv + temp_time;
                weight *= 0.6;
            }

            c += c1;

            #if defined(CLOUDS_DO_NOT_TINT_SKY)
                vec3 skycolour = color;
            #else
                vec3 skycolour = mix(skycolour2, skycolour1, normalized.y);
            #endif

            vec3 cloudcolour = cloudtint * clamp((clouddark + cloudlight*c), 0.0, 1.0);

            f = cloudcover + cloudalpha*f*r;

            #if defined(CLOUDS_ALPHA)
                vec3 result = mix(skycolour, mix(skycolour, cloudcolour, 0.5), clamp(f + c, 0.0, 1.0));
            #else
                vec3 result = mix(skycolour, clamp(skytint * skycolour + cloudcolour, 0.0, 1.0), clamp(f + c, 0.0, 1.0));
            #endif

            #if defined(CLOUDS_BELOW_HORIZON)
                float mix_amount = max(-normalized.y, 0.0);
            #else
                float mix_amount = max(normalized.y, 0.0);
            #endif

            out_color = mix(out_color, vec4( result * 0.5, 1.0 ), mix_amount);  // Clouds
            // out_color = vec4(vec3((old_uv.x > 0.0) == (old_uv.y > 0.0)), 1.0);  // Quadrants black/white
            // out_color = vec4(vec3((int(floor(old_uv.x)) % 2 == 0) == (int(floor(old_uv.y)) % 2 == 0)), 1.0);  // Checkerboard
        #endif

        #if defined(WATERFALL_ARENA) && !defined(CAVE)
            out_color.xyz = textureLod(tex2,normal,3.0).xyz * GetFogColorMult();
        #endif

    #else  // ^ defined(SKY)
        // Any other in-scene object type from now on:

        #if defined(SNOW_SHELL)
            if (snow_over < 0.004 || snow_out > 0.0) {
                discard;  // (none here, or only a breath: the land has it as a colour)
            }
        #endif
        #if defined(ROUGH_SHELL)
            if (rough_high < 0.0015 || rough_out > 0.0) {
                discard;  // (the land itself, or the other mesh)
            }
        #endif
        #if defined(SAND_CUT)
            {
                // (where the sand is pressed in its own mesh is drawn, lower than this)
                vec2 off = abs(world_vert.xz - sand_shell.xy);
                if (max(off.x, off.y) < sand_shell.w && texelFetch(tex40, ivec2(floor(world_vert.xz * sand_shell.z * 1024.0)) & 1023, 0).z > 0.5) {
                    discard;
                }
            }
        #endif
        #if defined(TERRAIN) && !defined(TERRAIN_NO_EDGE_FADE)
            float terrain_edge_fade = 0.0;
            float start = 450;
            float fade_dist = 50;

            if(abs(world_vert.x) > start || abs(world_vert.z) > start) {
                #if defined(DEPTH_ONLY)
                    discard;
                #endif

                terrain_edge_fade = min(1.0, (max(abs(world_vert.x), abs(world_vert.z)) - start) / fade_dist);
            }
        #endif

        #if defined(WIREFRAME)
            out_color = vec4(0.0,0.0,0.0,1.0);
            gl_FragDepth = gl_FragCoord.z + 0.001 * gl_FragCoord.w;  // (nearer: reversed-Z)

            return;
        #endif

        #if defined(HALFTONE_STIPPLE)
            if(int(gl_FragCoord.x) % 3 != 0 || int(gl_FragCoord.y) % 3 != 0){
                discard;
            }
        #endif

        vec3 ws_vertex = world_vert - cam_pos;

        vec4 ndcPos;
        ndcPos.xy = ((2.0 * gl_FragCoord.xy) - (2.0 * viewport.xy)) / (viewport.zw) - 1;
        ndcPos.z = gl_FragCoord.z; // (clip z is [0, 1]: reversed-Z, stage 4a)
        ndcPos.w = 1.0;

        vec4 clipPos = ndcPos / gl_FragCoord.w;
        vec4 eyePos = inv_proj_mat * clipPos;

        float zVal = ZCLUSTERFUNC(eyePos.z);

        zVal = max(0u, min(zVal, grid_size.z - 1u));

        uvec3 g = uvec3(uvec2(gl_FragCoord.xy) / cluster_width, zVal);

        out_color = vec4(0.0);

        // decal/light cluster stuff
        #if !(defined(NO_DECALS) || defined(DEPTH_ONLY))
            uint decal_cluster_index = NUM_GRID_COMPONENTS * ((g.y * grid_size.x + g.x) * grid_size.z + g.z);
            uint decal_val = texelFetch(cluster_buffer, int(decal_cluster_index)).x;
            uint decal_count = (decal_val >> COUNT_BITS) & COUNT_MASK;

            /*out_color.xyz = vec3(decal_count * 0.1);
            out_color.a = 1.0;

            return;*/
        #endif  // NO_DECALS

        uint light_cluster_index = NUM_GRID_COMPONENTS * ((g.y * grid_size.x + g.x) * grid_size.z + g.z) + 1u;

        #if defined(DEPTH_ONLY)
            uint light_val = 0U;
        #else
            uint light_val = texelFetch(cluster_buffer, int(light_cluster_index)).x;
        #endif //DEPTH_ONLY

        #if defined(DETAIL_OBJECT)
            float dist_fade = 1.0 - length(ws_vertex)/max_distance;
            dist_fade = min(1.0, max(0.0, dist_fade));
            dist_fade = 1.0 - pow(1.0 - dist_fade, 5.0 - tint_weight * 4.0);// 2.0 - tint_weight);

            CALC_COLOR_MAP

            #if defined(FLOWER_YELLOW) || defined(FLOWER_WHITE) || defined(FLOWER_PINK)
                {
                    // Overgrowth Online: the blue wildflower in another colour; its green stays
                    float petal = clamp((colormap.b - colormap.g) * 14.0, 0.0, 1.0);
                    float light = 0.16 + 1.9 * colormap.b;
                    #if defined(FLOWER_YELLOW)
                        vec3 hue = vec3(1.00, 0.70, 0.04);
                    #elif defined(FLOWER_WHITE)
                        vec3 hue = vec3(0.92, 0.90, 0.80);
                    #else
                        vec3 hue = vec3(0.86, 0.26, 0.46);
                    #endif
                    colormap.rgb = mix(colormap.rgb, hue * light, petal);
                }
            #endif

            #if defined(FALLEN_LEAVES)
                {
                    // Overgrowth Online: last year's leaves, brown to dull gold
                    float tone = clamp(0.5 + 0.8 * noise(world_vert.xz * 2.7), 0.0, 1.0);
                    colormap.rgb = (0.35 + 1.5 * dot(colormap.rgb, vec3(0.3, 0.6, 0.1))) * mix(vec3(0.125, 0.082, 0.048), vec3(0.235, 0.168, 0.086), tone);
                }
            #endif

            #if defined(PLANT)
                #if defined(NATURAL)
                {
                    // (a smaller picture of a plant has less alpha left, so its thin parts need a lower limit, but only as
                    // much lower as that. By distance alone, the stock way, a fern at 12 m was a solid black cabbage and
                    // a tuft of straw a slab)
                    vec2 texel = tc0 * vec2(textureSize(color_tex, 0));
                    vec2 across = dFdx(texel), along = dFdy(texel);
                    float mip = 0.5 * log2(max(max(dot(across, across), dot(along, along)), 1.0));
                    colormap.a *= 1.0 + 0.34 * min(mip, 5.0);
                }
                #else
                    colormap.a = pow(colormap.a, max(0.1,min(1.0,3.0/length(ws_vertex))));
                #endif

                // (Overgrowth Online: the stock thinned every blade's alpha from a third of
                // max_distance on, so far grass looked wispy and filled out as you came near;
                // now it stays whole and dissolves in place, envobject.vert's grass_dissolve)
                {
                    // (blade by blade across the card, not dots that stood still on the screen while the grass went by under them, user 12-23)
                    float card = floor(grass_dissolve * 0.5), going = grass_dissolve - 2.0 * card - 0.25;
                    if (going > 0.002 && going >= fract(52.9829189 * fract(floor(tc0.x * 28.0) * 0.06711056 + card * 0.3819660 + 0.017))) {
                        colormap.a = 0.0;
                    }
                }

                #if !defined(ALPHA_TO_COVERAGE)
                    if(colormap.a < 0.5){
                        discard;
                    }
                #else
                    colormap.a = 0.5 + (colormap.a - 0.5) * 2.0;

                    if(colormap.a < 0.0){
                        discard;
                    }
                #endif

                #if defined(DEPTH_ONLY)
                    out_color = vec4(vec3(1.0), colormap.a);

                    return;
                #endif
            #endif // PLANT

            #if defined(DEPTH_ONLY)
                out_color = vec4(1.0);

                return;
            #else  // DEPTH_ONLY
                vec4 normalmap = texture(normal_tex,tc0);
                vec3 normal = UnpackTanNormal(normalmap);
                vec3 ws_normal = tangent_to_world * normal;

                vec3 base_normalmap = texture(base_normal_tex,tc1).xyz;

                #if defined(TERRAIN)
                    vec3 base_normal = normalize((base_normalmap*vec3(2.0))-vec3(1.0));
                #else  // TERRAIN
                    //I'm assuming this normal is supposed to be in world space --Max
                    vec3 base_normal = normalize(normal_matrix * UnpackObjNormalV3(base_normalmap.xyz));
                #endif  // TERRAIN

                ws_normal = mix(ws_normal,base_normal,min(1.0,1.0-(dist_fade-0.5)));

                float preserve_wetness = 1.0;
                float ambient_mult = 1.0;
                float env_ambient_mult = 1.0;
                float roughness = 1.0;

                vec3 decal_diffuse_color = vec3(0.0);

                #if !defined(NO_DECALS)
                    float spec_amount = 0.0;
                    vec3 flame_final_color = vec3(0.0, 0.0, 0.0);;
                    float flame_final_contrib = 0.0;
                    CalculateDecals(colormap, ws_normal, spec_amount, roughness, preserve_wetness, ambient_mult, env_ambient_mult, decal_diffuse_color, world_vert, time, decal_val, flame_final_color, flame_final_contrib);
                #endif

                #if defined(SSAO_TEST)
                    env_ambient_mult *= SSAO(ws_vertex);
                #endif

                #define shadow_tex_coords tc1

                #if !defined(NO_DETAIL_OBJECT_SHADOWS)
                    vec4 shadow_coords[4];
                    shadow_coords[0] = shadow_matrix[0] * vec4(world_vert, 1.0);
                    shadow_coords[1] = shadow_matrix[1] * vec4(world_vert, 1.0);
                    shadow_coords[2] = shadow_matrix[2] * vec4(world_vert, 1.0);
                    shadow_coords[3] = shadow_matrix[3] * vec4(world_vert, 1.0);
                    CALC_SHADOWED

                    #if defined(SIMPLE_SHADOW)
                        shadow_tex.r *= ambient_mult;
                    #endif

                    shadow_tex.r *= CloudShadow(world_vert);
                #else
                    vec3 shadow_tex = vec3(0.5f);
                #endif

                // (Overgrowth Online RT: thin blades aren't in the prepass, so the light traced at their pixel is of what is
                // behind them on screen: shadows lay on the grass in front of them as if drawn over it, user 12-23. A blade
                // takes the sun from where its ray meets the ground, the AO and GI from the ground right under it; what is
                // in the prepass has its own)
                float rt_grass_ao = 1.0;
                #if defined(RT_LIGHTING)
                    ivec2 rt_grass_px = ivec2(gl_FragCoord.xy);
                    vec4 rt_grass = texelFetch(tex21, rt_grass_px, 0);
                    bool rt_grass_own = rt_grass.g > 0.0 && abs(rt_grass.g - gl_FragCoord.z) <= 0.001 * gl_FragCoord.z;
                    bool rt_grass_here = rt_grass_own;
                    float rt_mean = 0.0, rt_mean_ao = 1.0;  // (how much of a broad plant's light is the mean of the ground about it)
                    vec4 rt_mean_sh0 = vec4(0.0);
                    vec4 rt_mean_sh1 = vec4(0.0);
                    float rt_grass_up = clamp(grass_tip < 0.0 ? -1.0 - grass_tip : grass_tip, 0.0, 1.0);
                    if (rt_grass_own) {
                        if (rt_grass.r >= 0.0) {
                            shadow_tex.r = rt_grass.r * CloudShadow(world_vert);
                        }
                    } else {
                        vec2 grass_ndc = grass_clip.xy / grass_clip.w;
                        float grass_y = dFdy(grass_ndc.y) >= 0.0 ? 1.0 : -1.0;  // (which way the screen's rows go)
                        ivec2 rt_px;
                        vec4 at_sun = RtGrassGround(grass_sun, grass_ndc, grass_y, 0.03, rt_px);
                        vec4 at_foot = RtGrassGround(grass_foot, grass_ndc, grass_y, 0.12, rt_px);
                        if (at_foot.g > 0.0) {
                            rt_grass_here = true;
                            rt_grass = at_foot;
                            rt_grass_px = rt_px;
                        } else {  // (the foot is off the picture or hidden: what is close behind has much the same AO and GI)
                            rt_grass_here = rt_grass.g > 0.0 && rt_grass.g <= gl_FragCoord.z * 1.001 && gl_FragCoord.z - rt_grass.g <= 0.25 * gl_FragCoord.z;
                        }
                        // (that place is off the picture or hidden: the nearest to it on the way there from the foot that is seen. The
                        // shadow maps are the last resort: their coarse shade of the trees stood out along the picture's edge)
                        ivec2 rt_there;
                        for (float way = 0.6; at_sun.g <= 0.0 && way > 0.1 && grass_sun.w > 0.0; way -= 0.2) {
                            at_sun = RtGrassGround(mix(grass_foot, grass_sun, way), grass_ndc, grass_y, 0.03, rt_there);
                        }
                        if (at_sun.g <= 0.0 && rt_grass_here) {
                            at_sun = rt_grass;
                        }
                        if (at_sun.g > 0.0 && at_sun.r >= 0.0) {
                            // (the ground is shaded by the grass too, rt_shadow.comp's kThroughGrass at the least: a blade has that at its
                            // foot, none at its tip)
                            shadow_tex.r = mix(at_sun.r, min(1.0, at_sun.r / 0.42), sqrt(rt_grass_up));
                            shadow_tex.r *= CloudShadow(world_vert);
                        }
                        // (from some 20 m on all of them fall on much the same few pixels, and it was a third of what grass costs)
                        float rt_looks = 1.0 - smoothstep(15.0, 24.0, grass_clip.w);
                        if (grass_tip < 0.0 && grass_over > 0.02 && rt_looks > 0.0) {
                            // (a broad plant, a fern: one pixel's light striped it wherever tufts of grass hid that ground on screen,
                            // blade by blade another place's, or none of the traced light at all, user 12-24. The mean of the ground about
                            // there and on the way from the foot, the sun without the plants. What lies on the ground has the ground's own)
                            vec4 sh0;
                            vec4 sh1;
                            vec3 rt_soft = RtGrassAbout(grass_foot, grass_sun, grass_ndc, grass_y, sh0, sh1);
                            if (rt_soft.z > 0.0) {
                                rt_mean = smoothstep(0.02, 0.10, grass_over) * rt_looks;
                                rt_mean_ao = rt_soft.y;
                                rt_mean_sh0 = sh0;
                                rt_mean_sh1 = sh1;
                                if (rt_grass.r >= 0.0) {
                                    shadow_tex.r = mix(shadow_tex.r, rt_soft.x * mix(0.65, 1.0, sqrt(rt_grass_up)) * CloudShadow(world_vert), rt_mean);
                                }
                            }
                        }
                    }
                    if (!rt_grass_here && rt_mean > 0.0) {
                        rt_grass_here = true;
                        rt_mean = 1.0;
                    }
                    if (rt_grass_here) {
                        rt_grass_ao = mix(1.0, mix(mod(rt_grass.b, 256.0) * (1.0 / 255.0), rt_mean_ao, rt_mean), 0.5);  // (half strength: full, a field read darker than the game's)
                        #if !defined(PLANT)
                            if (rt_grass_own) {  // (a stone's own, whole as any rock's)
                                rt_grass_ao = mod(rt_grass.b, 256.0) * (1.0 / 255.0);
                            }
                        #endif
                        if (grass_tip >= 0.0) {
                            // (a patch of many blades takes its ground's light whole: a field of it was
                            // one flat colour. Less of it gets down between the blades)
                            rt_grass_ao *= mix(0.45, 1.35, sqrt(grass_tip));
                        }
                    }
                #endif

                vec3 ambient_cube_color[6];

                for(int i=0; i<6; ++i){
                    ambient_cube_color[i] = vec3(0.0);
                }

                bool use_amb_cube = false;

                #if defined(CAN_USE_LIGHT_PROBES)
                    use_amb_cube = GetAmbientCube(world_vert, num_tetrahedra, ambient_color_buffer, ambient_cube_color, 0u);
                #endif

                #if defined(NATURAL)
                    const float natural_shade = NATURAL_SHADE;
                #else
                    const float natural_shade = 1.0;
                #endif
                CALC_DIRECT_DIFFUSE_COLOR

                diffuse_color += decal_diffuse_color;  // Is zero if decals aren't enabled

                #if defined(RT_LIGHTING) && defined(RT_GI)
                if (rt_grass_here) {
                    // (resolved toward the sky, the way rt_gi traces a blade: a thin card's own
                    // normal would turn half of it away from the light its ground gets. A stone has sides)
                    #if defined(PLANT)
                        const vec3 rt_toward = vec3(0.0, 1.0, 0.0);
                    #else
                        vec3 rt_toward = rt_grass_own ? ws_normal : vec3(0.0, 1.0, 0.0);
                    #endif
                    diffuse_color += RtGiResolve(mix(texelFetch(tex22, rt_grass_px, 0), rt_mean_sh0, rt_mean), mix(texelFetch(tex23, rt_grass_px, 0), rt_mean_sh1, rt_mean),
                                                 rt_toward) * GetAmbientContrib(1.0) * natural_shade * rt_grass_ao;
                } else
                #endif
                if(!use_amb_cube){
                    diffuse_color += LookupCubemapSimpleLod(ws_normal, spec_cubemap, 5.0) * GetAmbientContrib(1.0) * natural_shade * ambient_mult * env_ambient_mult * rt_grass_ao;
                } else {
                    diffuse_color += SampleAmbientCube(ambient_cube_color, ws_normal) * GetAmbientContrib(1.0) * natural_shade * ambient_mult * env_ambient_mult * rt_grass_ao;
                }

                #if defined(NATURAL)
                    if (weather_flash.w > 0.0) {
                        diffuse_color += NaturalFlash(vec3(0.0, 1.0, 0.0), diffuse_color, spec_cubemap) * rt_grass_ao;
                    }
                    diffuse_color += textureLod(spec_cubemap, vec3(0.0, 1.0, 0.0), 5.0).xyz * (NATURAL_SKYLIGHT * rt_grass_ao);
                #endif

                vec3 spec_color = vec3(0.0);

                #if defined(DAMP_FOG) || defined(RAINY) || defined(WET) || defined(MISTY) || defined(VOLCANO) || defined(WATERFALL_ARENA) || defined(SKY_ARK) || defined(SHADOW_POINT_LIGHTS)
                    ambient_mult *= env_ambient_mult;  // Make ambient shadows apply to point lights
                #endif

                CalculateLightContrib(diffuse_color, spec_color, ws_vertex, world_vert, ws_normal, roughness, light_val, ambient_mult);

                #if defined(NATURAL) && defined(PLANT)
                    // (a thin blade: lit from both sides alike, and the sun shines through it, most when looked at
                    // against the light. Roots stand in each other's shade)
                    {
                        float against = pow(max(0.0, dot(normalize(ws_vertex), ws_light)), 4.0);
                        vec3 sun_in = GetDirectColor(shadow_tex.r) * primary_light_color.a;
                        diffuse_color = mix(diffuse_color, diffuse_color * 0.45 + sun_in * 0.30, 0.75);
                        // (down among the others the light has come through some of them first: less of it, and greener)
                    float blade_up = clamp(grass_tip < 0.0 ? -1.0 - grass_tip : grass_tip, 0.0, 1.0);
                    diffuse_color += sun_in * mix(vec3(0.34, 0.44, 0.09), vec3(0.54, 0.56, 0.15), blade_up) * (0.10 + 1.3 * against);
                        #if defined(PBR)
                            // (white ground lights them from below: against it a blade in its own shade was black)
                            diffuse_color += GetDirectColor(mix(0.5, 1.0, shadow_tex.r)) * (primary_light_color.a * 0.20 * snow_now.y);
                        #endif
                    }
                #endif

                // Put it all together
                vec3 base_color = texture(base_color_tex,tc1).rgb * color_tint;
                float overbright_adjusted = dist_fade * overbright;
                colormap.xyz = mix(base_color, mix(colormap.xyz, base_color * colormap.xyz / avg_color, tint_weight), dist_fade);
                colormap.xyz *= 1.0 + overbright_adjusted;
                #if defined(NATURAL) && defined(PLANT)
                    {
                        // (living green has next to no blue in it; straw and seed heads have: without it they went orange)
                        // (no two square metres of a meadow alike: tone drifts over it)
                        float up = grass_tip < 0.0 ? clamp(-1.0 - grass_tip, 0.0, 1.0) : grass_tip;
                        float drift = 0.6 * noise(world_vert.xz * 0.21) + 0.4 * noise(world_vert.xz * 1.3 + 17.0);
                        #if !defined(FALLEN_LEAVES)
                            colormap.xyz = GrassTone(colormap.xyz, base_color, up, drift, leafy);
                        #else
                        float living = clamp((colormap.g / max(colormap.r, 0.001) - 1.0) * 7.0, 0.0, 1.0);
                        if (leafy > 0.5) {
                            colormap.xyz = LeafGreen(colormap.xyz * vec3(0.52, 0.61, 0.35));
                        } else {
                            colormap.xyz *= mix(vec3(0.70, 0.72, 0.66), vec3(0.80, 0.76, 0.40), living);
                            colormap.xyz = GrassGreen(colormap.xyz);
                        }
                        colormap.xyz *= (1.0 + 0.30 * drift) * mix(0.42, 1.05, smoothstep(0.0, 0.55, up));
                        float dry_tip = (1.0 - leafy) * living * smoothstep(0.35, 1.0, up) * clamp(0.28 + 0.65 * drift, 0.0, 0.62);
                        colormap.xyz = mix(colormap.xyz, dot(colormap.xyz, vec3(0.3, 0.6, 0.1)) * vec3(1.34, 1.17, 0.50), dry_tip);
                        #if defined(PBR)
                            // (in autumn golden, in winter pale straw)
                            colormap.xyz *= mix(vec3(1.0), vec3(1.55, 1.18, 0.75), season_now.z);
                            colormap.xyz = mix(colormap.xyz, dot(colormap.xyz, vec3(0.3, 0.6, 0.1)) * vec3(1.42, 1.13, 0.72), 0.92 * snow_now.w);
                        #endif
                        #endif
                    }
                #endif

                #if defined(SWAMP) || defined(SWAMP2) || defined(CAVE_ARENA)
                    float opac = 0.0;

                    if(world_vert.y < kBeachLevel ){
                        #if defined(CAVE_ARENA)
                            float mult = 10.0;
                        #else
                            float mult = 5.0;
                        #endif

                        opac = max(0.0, (kBeachLevel - world_vert.y)*mult);
                        opac = min(1.0, opac);
                    }

                    colormap.xyz *= mix(1.0, 0.3, opac);

                    #if !defined(TERRAIN)
                        opac = max(opac, 0.7);
                    #endif

                    roughness *= mix(1.0, 0.0, opac);
                #endif

                #if defined(PBR)
                    colormap.xyz *= 1.0 - 0.18 * weather_ground.x;
                    if (snow_now.y > 0.0) {
                        // (it lies on the tufts, more of it on some than on others)
                        float tip = grass_tip < 0.0 ? -1.0 - grass_tip : grass_tip;
                        float white = snow_now.y * SnowOpen(world_vert) * clamp(0.50 + 0.40 * tip + 0.35 * SnowPatches(world_vert * 1.7), 0.0, 0.95);
                        white *= 1.0 - 0.75 * SnowTrodden(world_vert.xz);  // (whoever went through it shook it off)
                        colormap.xyz = mix(colormap.xyz, SnowColor(world_vert, 0.0), white);
                    }
                #endif
                vec3 color = diffuse_color * colormap.xyz;
                #if defined(PBR)
                    {
                        // Overgrowth Online: what it reflects of the sun and the sky (pbr.glsl)
                        vec3 view = normalize(-ws_vertex), n = normalize(ws_normal);
                        n *= dot(n, view) < 0.0 ? -1.0 : 1.0;
                        float rough = pbr_material.x, shut = rt_grass_ao;
                        if (pbr_material.w > 0.0) {
                            vec3 m = texture(tex24, tc0).xyz;
                            shut *= m.x;
                            rough = m.y;
                        }
                        rough = max(rough, mix(0.68, 0.46, weather_ground.x));  // (a tuft is blades every which way: no one blade's wax shows from afar)
                        pbr_f0 = vec3(pbr_material.z);
                        pbr_alpha2 = pow(max(rough, kPbrLeastRoughness), 4.0);
                        pbr_edge = min(PbrEdge(pbr_f0, rough), 0.06);  // (no white sheen over a field seen low)
                        float nv = clamp(dot(n, view), 0.0, 1.0);
                        vec3 back = PbrSurroundings(pbr_f0, rough, nv), around, way = reflect(-view, n);
                        #if defined(RT_LIGHTING) && defined(RT_GI)
                        if (rt_grass_here) {
                            around = RtGiResolve(mix(texelFetch(tex22, rt_grass_px, 0), rt_mean_sh0, rt_mean), mix(texelFetch(tex23, rt_grass_px, 0), rt_mean_sh1, rt_mean), way);
                        } else
                        #endif
                        {
                            around = textureLod(spec_cubemap, way, rough * 5.0).xyz * ambient_mult * env_ambient_mult;
                        }
                        vec3 shine = PbrSpecular(n, view, ws_light);
                        #if defined(PLANT)
                            shine *= 0.35;  // (blades in front of blades)
                            back *= 0.5;
                        #endif
                        color = color * (1.0 - back) + around * clamp(shut, 0.0, 1.0) * back + GetDirectColor(shadow_tex.r) * primary_light_color.a * shine;
                    }
                #endif

                #if defined(ALBEDO_ONLY)
                    out_color = colormap;

                    return;
                #endif

                float haze_amount = GetHazeAmount(ws_vertex, haze_mult);

                #if !defined(MISTY) && !defined(RAINY) && !defined(WET) && !defined(MISTY2) && !defined(WATER_HORIZON) && !defined(SKY_ARK) && !defined(WATERFALL_ARENA)
                    vec3 fog_color = textureLod(spec_cubemap,ws_vertex ,5.0).xyz;
                #else
                    vec3 fog_color = textureLod(spec_cubemap,ws_vertex ,3.0).xyz;
                #endif

                #if defined(SNOW_EVERYWHERE2)
                    fog_color = vec3(1.0);
                #endif

                #if defined(VOLUME_SHADOWS)
                    fog_color.xyz *= mix(VolumeShadow(world_vert), 1.0, 0.3);
                #endif

                fog_color *= GetFogColorMult();
                #if defined(NATURAL)
                    color = NaturalHaze(UnderWater(color, ws_vertex, cam_pos), ws_vertex, spec_cubemap);
                #else
                    color = mix(color, fog_color, haze_amount);
                #endif

                #if defined(PLANT)
                    CALC_FINAL_ALPHA
                #else
                    CALC_FINAL
                #endif

                return;
            #endif // DEPTH_ONLY
        #elif defined(PARTICLE)
            #if defined(INSTANCED)
                vec4 color_tint = instance_color[instance_id];
                float size = length(instance_transform[instance_id] * vec4(0,0,1,0));
            #endif

            vec4 colormap = texture(tex0, tex_coord);

            #if defined(WATER)
                if(colormap.a * color_tint.a < 0.5){
                    discard;
                }
            #endif

            float random = rand(gl_FragCoord.xy);

            #if defined(DEPTH_ONLY)
                if(colormap.a *color_tint.a < random){
                    discard;
                }

                return;
            #else
                float spec_amount = 0.0;
                vec3 flame_final_color = vec3(0.0, 0.0, 0.0);;
                float flame_final_contrib = 0.0;
                vec3 ws_normal = vec3(1.0, 0.0, 0.0);
                float roughness = 0.0;
                float preserve_wetness = 1.0;
                float ambient_mult = 1.0;
                float env_ambient_mult = 1.0;
                vec3 decal_diffuse_color = vec3(0.0);

                #if !defined(NO_DECALS)
                    CalculateDecals(colormap, ws_normal, spec_amount, roughness, preserve_wetness, ambient_mult, env_ambient_mult, decal_diffuse_color, world_vert, time, decal_val, flame_final_color, flame_final_contrib);

                    if(ws_normal == vec3(-1.0)){
                        discard;
                    }
                #endif

                vec4 shadow_coords[4];

                int num_samples = 2;
                vec3 far = world_vert + normalize(world_vert-cam_pos) * size * 0.5;
                vec3 near = world_vert - normalize(world_vert-cam_pos) * size * 0.5;
                float shadowed = 0.0;

                for(int i=0; i<num_samples; ++i){
                    vec3 sample_vert = mix(far, near, (i+random)/float(num_samples));
                    ws_vertex = sample_vert - cam_pos;
                    shadow_coords[0] = shadow_matrix[0] * vec4(sample_vert, 1.0);
                    shadow_coords[1] = shadow_matrix[1] * vec4(sample_vert, 1.0);
                    shadow_coords[2] = shadow_matrix[2] * vec4(sample_vert, 1.0);
                    shadow_coords[3] = shadow_matrix[3] * vec4(sample_vert, 1.0);
                    float len = length(ws_vertex);
                    shadowed += GetCascadeShadow(shadow_sampler, shadow_coords, len);
                }

                shadowed /= float(num_samples);
                shadowed *= CloudShadow(world_vert);
                shadowed = 1.0 - shadowed;

                float env_depth = LinearizeDepth(textureLod(tex5,gl_FragCoord.xy / viewport_dims, 0.0).r);
                float particle_depth = LinearizeDepth(gl_FragCoord.z);
                float depth = env_depth - particle_depth;
                float depth_blend = depth / size * 0.5;
                depth_blend = max(0.0,min(1.0,depth_blend));
                depth_blend *= max(0.0,min(1.0, particle_depth*0.5-0.1));

                #if defined(NORMAL_MAP_TRANSLUCENT)
                    vec4 normalmap = texture(tex1, tex_coord);
                    ws_normal = vec3(tangent_to_world3 * normalmap.b +
                        tangent_to_world1 * (normalmap.r*2.0-1.0) +
                        tangent_to_world2 * (normalmap.g*2.0-1.0));
                    float surface_lighting = GetDirectContribSoft(ws_light, ws_normal, 1.0);
                    float subsurface_lighting = GetDirectContribSoft(ws_light, ws_light, 1.0) * 0.5;
                    float thickness = min(1.0,pow(colormap.a*color_tint.a*depth_blend,2.0)*2.0);
                    float NdotL = mix(subsurface_lighting, surface_lighting, thickness);
                    NdotL *= (1.0-shadowed);
                    vec3 diffuse_color = GetDirectColor(NdotL);
                    vec3 ambient_color = GetAmbientColor(world_vert, ws_normal);//LookupCubemapSimpleLod(ws_normal, tex3, 5.0);
                #elif defined(SPLAT)
                    vec4 normalmap = texture(tex1, tex_coord);
                    //normalmap.xyz = vec3(0.5, 0.5, 1.0);
                    ws_normal = vec3(tangent_to_world3 * normalmap.b +
                        tangent_to_world1 * (normalmap.r*2.0-1.0) +
                        tangent_to_world2 * (normalmap.g*2.0-1.0));
                    ws_normal = normalize(ws_normal);
                    vec3 diffuse_color = GetDirectColor(GetDirectContribSoft(ws_light, ws_normal, 1.0 - shadowed)*0.5);
                    vec3 ambient_color = GetAmbientColor(world_vert, ws_normal);//LookupCubemapSimpleLod(ws_normal, tex3, 5.0);
                #elif defined(WATER)
                    vec4 normalmap = texture(tex1, tex_coord);
                    ws_normal = vec3(tangent_to_world3 * normalmap.b +
                        tangent_to_world1 * (normalmap.r*2.0-1.0) +
                        tangent_to_world2 * (normalmap.g*2.0-1.0));

                    vec3 diffuse_color = GetDirectColor(GetDirectContribSoft(ws_light, ws_normal, 1.0 - shadowed)*0.5);
                    vec3 ambient_color = GetAmbientColor(world_vert, ws_normal);//LookupCubemapSimpleLod(ws_normal, tex3, 5.0);
                #else
                    float NdotL = GetDirectContribSimple((1.0-shadowed)*0.25);
                    vec3 diffuse_color = GetDirectColor(NdotL);
                    //vec3 ambient_color = LookupCubemapSimpleLod(cam_pos - world_vert, tex3, 5.0);
                    vec3 ambient_color = GetAmbientColor(world_vert, cam_pos - world_vert);
                #endif

                diffuse_color += ambient_color * GetAmbientContrib(1.0) * env_ambient_mult;
                diffuse_color += decal_diffuse_color;  // Is zero if decals aren't enabled

                CalculateLightContribParticle(diffuse_color, world_vert, light_val);

                vec3 particle_paint = color_tint.xyz;
                #if defined(NATURAL) && !defined(SPLAT) && !defined(WATER) && !defined(GLOW)
                    // (Overgrowth Online: dust and what a foot throws up. No dust is brighter than snow, the land's own is 0.35: white by
                    // their files, and lit by this land's strong sun, they were clouds of light, user 12-24. The shade as the ground behind has it)
                    particle_paint *= min(1.0, 0.34 / max(max(particle_paint.r, particle_paint.g), max(particle_paint.b, 0.001)));
                    #if defined(RT_LIGHTING)
                        vec4 rt_dust = texelFetch(tex21, ivec2(gl_FragCoord.xy), 0);
                        if (rt_dust.g > 0.0) {
                            float rt_dust_near = 1.0 - smoothstep(0.8, 2.5, abs(depth));
                            diffuse_color *= mix(1.0, mod(rt_dust.b, 256.0) * (1.0 / 255.0), rt_dust_near);
                        }
                    #endif
                #endif
                vec3 color = diffuse_color * colormap.xyz * particle_paint;

                #if defined(SPLAT)
                    vec3 blood_spec = vec3(GetSpecContrib(ws_light, normalize(ws_normal), ws_vertex, 1.0, 200.0)) * (1.0-shadowed);
                    blood_spec *= 10.0;
                    vec3 spec_map_vec = reflect(ws_vertex, mix(tangent_to_world3, ws_normal, 0.5));

                    #if defined(NO_REFLECTION_CAPTURE)
                        vec3 reflection_color = vec3(0.0);
                    #else
                        vec3 reflection_color = LookUpReflectionShapes(ref_cap_cubemap, world_vert, normalize(spec_map_vec), 0.0);
                    #endif

                    color = mix(color, (blood_spec + reflection_color), 0.1);
                #elif defined(WATER)
                    vec3 blood_spec = vec3(GetSpecContrib(ws_light, normalize(ws_normal), ws_vertex, 1.0, 200.0)) * (1.0-shadowed);
                    blood_spec *= 10.0;
                    vec3 spec_map_vec = reflect(ws_vertex,ws_normal);

                    #if defined(NO_REFLECTION_CAPTURE)
                        vec3 reflection_color = vec3(0.0);
                    #else
                        vec3 reflection_color = LookUpReflectionShapes(ref_cap_cubemap, world_vert, normalize(spec_map_vec), 0.0);
                    #endif

                    float glancing = max(0.0, min(1.0, 1.0 + dot(normalize(ws_vertex), ws_normal)));
                    float fresnel = pow(glancing, 6.0);
                    fresnel = mix(fresnel, 1.0, 0.05);
                    //color = pow(max(0.0, dot(ws_light, mix(normalize(ws_vertex), -ws_normal, 0.2))), 5.0) * (1.0-shadowed) * 2.0 * primary_light_color.a * primary_light_color.xyz;

                    #if !defined(NO_REFLECTION_CAPTURE)
                        color = LookUpReflectionShapes(ref_cap_cubemap, world_vert, normalize(mix(normalize(ws_vertex), -ws_normal, 0.5)), 0.0);
                    #endif

                    color = mix(color, (blood_spec + reflection_color), fresnel);
                    color = mix(color, diffuse_color, 0.3);
                    colormap.a *= 0.5;
                #endif

                #if defined(GLOW)
                    color.xyz = colormap.xyz*color_tint.xyz*5.0;
                #endif

                float alpha = min(1.0, colormap.a*color_tint.a*depth_blend);

                #if defined(SPLAT)
                    if(alpha < 0.3){
                        discard;
                    }

                    alpha = min(1.0, (alpha - 0.3) * 6.0);
                #endif

                float haze_amount = GetHazeAmount(ws_vertex, haze_mult);
                vec3 fog_color = textureLod(spec_cubemap,ws_vertex ,5.0).xyz;

                #if defined(SNOW_EVERYWHERE2)
                    fog_color = vec3(1.0);
                #endif

                fog_color *= GetFogColorMult();
#if defined(NATURAL)
                color = NaturalHaze(UnderWater(color, ws_vertex, cam_pos), ws_vertex, spec_cubemap);
                #else
                color = mix(color, fog_color, haze_amount);
                #endif

                out_color = vec4(color, alpha);

                #if defined(ALBEDO_ONLY)
                    out_color = vec4(colormap.xyz*color_tint.xyz, alpha);

                    return;
                #endif
            #endif

            //out_color.xyz = vec3(pow(colormap.a,2.0));
            //out_color = vec4(1.0);
        #else
            #if defined(NO_INSTANCE_ID)
                int instance_id = 0;
            #endif

            #if defined(CHARACTER)
                #if defined(FUR_SHELL) && defined(DEPTH_ONLY)
                    float alpha = 1.0, hair_up;
                    uint hair_id;
                    if (!FurHair(texture(fur_tex, fur_tex_coord).r * kFurLongest, length(fwidth(fur_root.xyz)) * 0.7, fur_wet, hair_up, hair_id)) {
                        discard;
                    }
                #elif defined(FUR_SHELL)
                    const float alpha = 1.0;
                    FurHair(texture(fur_tex, fur_tex_coord).r * kFurLongest, length(fwidth(fur_root.xyz)) * 0.7, fur_wet, fur_up, fur_id);
                    fur_told = FurTold(length(fwidth(fur_root.xyz)) * 0.7) * FurSide(normalize(world_vert - cam_pos), normalize(fur_along));
                #else
                float alpha = texture(fur_tex, fur_tex_coord).a;
                #endif
            #else
                #if !defined(TERRAIN)
                    vec2 base_tex_coords = frag_tex_coords;

                    #if !defined(ITEM)
                        vec4 instance_color_tint = GetInstancedColorTint(instance_id);
                    #endif

                    #if defined(DETAILMAP4)
                        vec2 detail_coords = base_tex_coords*GetInstancedDetailScale(instance_id).xy;
                    #endif
                #endif

                #ifdef POM_SINGLE
                    if (pbr_material.w > 0.0) {
                        pomTrace(
                            base_tex_coords, pomDx, pomDy, pomPx, pomPy,
                            ws_vertex, vec4(1.0), 1.0, pomSunVisibility
                        );
                    }

                    vec4 colormap = textureGrad(
                        tex0, base_tex_coords, pomDx, pomDy
                    );

                #elif defined(DETAILMAP4) && !defined(DEPTH_ONLY)
                    // The underlying mesh or terrain-wide colour stays anchored.
                    vec4 meshColor = textureGrad(
                        tex0, base_tex_coords, pomDx, pomDy
                    );
                    vec4 colormap = meshColor;

                #else
                    #if defined(CARD)
                        base_tex_coords = card.world.xy * 0.35 + card.world.zx * 0.21;  // (for the seasons' order of its leaves)
                        vec4 colormap = card.color;
                    #else
                    vec4 colormap = texture(tex0, base_tex_coords);
                    #endif
                    #if defined(PLANT)
                        // Overgrowth Online: the seasons (Source/Weather/season.h, winter.h). In autumn the leaves turn, each tree in its own time and
                        // colour (season.cpp, Late and Autumn), then fall, a few at a time, the twigs stay; in spring they come back bright green, by the
                        // summer they have a hint of yellow. The colours are put on after the tree's own tint, further down
                        vec4 leaf_turned = vec4(0.0);  // (into what, how much)
                        float leaf_new = 0.0, leaf_old = 0.0;
                        if (dot(winter_leaf, vec4(1.0)) > 0.0) {
                            if (winter_leaf.x > 1.5) {
                                leaf_turned = vec4(1.12, 0.97, 0.84, 1.0);  // (bare twigs: grey wood)
                            } else {
                                float leafy = smoothstep(0.08, 0.30, (max(colormap.r, colormap.g) - colormap.b) / max(max(colormap.r, colormap.g), 0.02));
                                vec2 bit = floor(base_tex_coords * 44.0 + 0.7 * sin(base_tex_coords.yx * 61.0));
                                float order = fract(52.9829189 * fract(dot(bit, vec2(0.06711056, 0.00583715)) + dot(floor(world_vert * 0.7), vec3(0.173, 0.271, 0.397))));
                                float late = 1.0 - smoothstep(0.15, 0.85, WindNoise(world_vert.xz * 0.13));
                                float hue = smoothstep(0.15, 0.85, WindNoise(world_vert.xz * 0.06 + 37.0));
                                float gone = clamp(1.5 * winter_leaf.x - 0.5 * late, 0.0, 1.0);
                                colormap.a *= 1.0 - min(1.0, 2.0 * leafy) * step(order, gone * 1.001 - 0.001);
                                float turns = smoothstep(0.0, 1.0, winter_leaf.y * 2.0 - 0.75 * late - 0.25 * order);
                                vec3 into = hue < 0.6 ? mix(vec3(1.55, 1.12, 0.22), vec3(1.75, 0.80, 0.20), smoothstep(0.35, 0.6, hue)) : mix(vec3(1.75, 0.80, 0.20), vec3(1.80, 0.50, 0.24), smoothstep(0.72, 0.9, hue));
                                into = mix(into, vec3(1.18, 0.70, 0.33), max(0.8 * smoothstep(0.45, 0.95, gone), 0.55 * step(0.86, order)));
                                leaf_turned = vec4(into, 0.92 * min(1.0, 3.0 * leafy) * turns);
                                leaf_new = leafy * winter_leaf.z;
                                leaf_old = leafy * (1.0 - turns);
                            }
                        }
                    #endif
                #endif
                #if defined(CARD)
                    leaf_turned.a *= 1.0 - card.wood;
                    leaf_new *= 1.0 - card.wood;
                    leaf_old *= 1.0 - card.wood;
                    colormap.a = mix(colormap.a, card.color.a, step(0.5, card.wood));
                #elif defined(CROWN_LOD)
                    // (a far crown's clusters go leaf by leaf: envobject.vert, CrownPoint. The spots lie on the leaves, so nothing crawls)
                    if (crown_there < 0.999) {
                        vec2 leaf_at = floor(base_tex_coords * 22.0 + 0.6 * sin(base_tex_coords.yx * 37.0));
                        if (fract(52.9829189 * fract(dot(leaf_at, vec2(0.06711056, 0.00583715)))) >= crown_there) {
                            colormap.a = 0.0;
                        }
                    }
                #endif
                #ifdef LOD_FADE
                    // (A discard before this read leaves it without its neighbours, so without a sure mip: the depth
                    // prepass and the colour pass then cut out other leaves, and OpenGL showed white ones)
                    if (lod_gone) {
                        discard;
                    }
                #endif
            #endif

            vec4 shadow_coords[4];

            #if !defined(DEPTH_ONLY)
                #if defined(SAND_SHELL)
                    // (the maps and the traced scene have the land without the hole: looked for from its surface)
                    vec3 over_ground = world_vert + vec3(0.0, max(0.0, sand_down), 0.0);
                #else
                    #define over_ground world_vert
                #endif
                shadow_coords[0] = shadow_matrix[0] * vec4(over_ground, 1.0);
                shadow_coords[1] = shadow_matrix[1] * vec4(over_ground, 1.0);
                shadow_coords[2] = shadow_matrix[2] * vec4(over_ground, 1.0);
                shadow_coords[3] = shadow_matrix[3] * vec4(over_ground, 1.0);
            #endif

            #if defined(CHARACTER)
                #if !defined(ALPHA_TO_COVERAGE)
                    if(alpha < 0.6){
                        discard;
                    }
                #else
                    if(alpha < 0.0){
                        discard;
                    }
                #endif
            #else
                #if defined(ALPHA)
                    #if !defined(ALPHA_TO_COVERAGE)
                        if(colormap.a < 0.5){
                            discard;
                        }
                    #else
                        colormap.a = 0.5 + (colormap.a - 0.5) * 2.0;

                        if(colormap.a < 0.0){
                            discard;
                        }
                    #endif
                #endif
            #endif

            #if defined(DEPTH_ONLY)
                #if defined(CHARACTER)
                    out_color = vec4(0.0, 0.0, 0.0, alpha);
                #elif defined(ALPHA)
                    out_color = vec4(vec3(1.0), colormap.a);
                #else
                    out_color = vec4(vec3(1.0), 1.0);
                #endif

                return;
            #else
                #if defined(DETAILMAP4)
                    #if defined(TEXEL_DENSITY_VIZ)
                        int max_res[2];
                        max_res[0] = max(textureSize(tex0,0)[0], textureSize(tex1,0)[0]);
                        max_res[1] = max(textureSize(tex0,0)[1], textureSize(tex1,0)[1]);
                        out_color.xyz = vec3((int(tc0[0] * max_res[0] / 32.0)+int(tc0[1] * max_res[1] / 32.0))%2);
                        max_res[0] = max(textureSize(detail_color, 0)[0], textureSize(detail_normal, 0)[0]);
                        max_res[1] = max(textureSize(detail_color, 0)[1], textureSize(detail_normal, 0)[1]);
                        out_color.xyz += vec3((int(detail_coords[0] * max_res[0] / 32.0)+int(detail_coords[1] * max_res[1] / 32.0))%2);
                        out_color.xyz *= 0.5;
                        out_color.a = 1.0;

                        return;
                    #endif

                    #if defined(SCANNED_ROCK)
                        vec4 weight_map = vec4(1.0, 0.0, 0.0, 0.0);  // (it has one skin. And no more than 32 things can be read here)
                    #else
                    vec4 weight_map = textureGrad(
                        weight_tex, base_tex_coords, pomDx, pomDy
                    );
                    #endif

                    weight_map.w = max(
                        0.0, 1.0 - (weight_map.x + weight_map.y + weight_map.z)
                    );
                    #if defined(PBR)
                        float pbr_cover = 0.0;  // (turf and moss that lie on it)
                    #endif

                    #if defined(HEIGHT_BLEND)
                        float heights[4];

                        for(int i=0; i<4; ++i){
                            #ifdef TERRAIN
                                heights[i] = weight_map[i] + textureGrad(
                                    detail_normal, vec3(detail_coords * LAYER_TILES(i), i),
                                    groundDx * LAYER_TILES(i), groundDy * LAYER_TILES(i)
                                ).a;
                            #else
                                heights[i] = weight_map[i] + texture(detail_normal, vec3(detail_coords, i)).a;
                            #endif
                        }

                        for(int i=0; i<4; ++i){
                            weight_map[i] = pow(heights[i], 16.0);
                        }
                    #endif

                    float total = weight_map[0] + weight_map[1] + weight_map[2] + weight_map[3];
                    weight_map /= total;
                    CALC_DETAIL_FADE

                    #if defined(BEACH) && defined(TERRAIN)
                        if(world_vert.y < 16.9){
                            detail_fade = mix(detail_fade, 1.0, min(0.8, (16.9 - world_vert.y)*3.0));
                        }
                    #endif

                    #ifdef POM_GROUND
                        // Layers without a material map contribute zero depth.
                        vec4 groundW = weight_map * step(vec4(0.0), pbr_layer_maps);
                        #ifdef NATURAL
                            // (turf and sand: a centimetre or two, under grass or the sand's own shapes. Half of what the relief cost)
                            groundW.x = 0.0;
                            if (sand_map.w > 0.0) {
                                groundW.w = 0.0;
                            }
                        #endif

                        if (any(greaterThan(groundW, vec4(0.02)))) {
                            pomTrace(
                                detail_coords, groundDx, groundDy, pomPx, pomPy,
                                ws_vertex, groundW, 1.0 - detail_fade,
                                pomSunVisibility
                            );
                        }
                    #endif

                    // Get normal
                    float color_tint_alpha;
                    mat3 ws_from_ns;

                    #if defined(TERRAIN)
                        vec3 base_normalmap = textureGrad(
                            tex1, base_tex_coords, pomDx, pomDy
                        ).xyz;
                        vec3 base_normal = normalize((base_normalmap*vec3(2.0))-vec3(1.0));
                        vec3 base_bitangent = normalize(cross(frag_tangent,base_normal));
                        vec3 base_tangent = normalize(cross(base_normal,base_bitangent));
                    #else
                        vec4 base_normalmap = textureGrad(tex1, base_tex_coords, pomDx, pomDy);
                        color_tint_alpha = base_normalmap.a;

                        #if defined(TURNED)
                            // (Overgrowth Online: a model joined from parts that were turned (tree_baker.cpp): its texture's normals
                            // are the unturned part's, its corners' normals were turned with it)
                            vec3 base_normal = normalize(tan_to_obj[2]);
                        #elif defined(BASE_TANGENT)
                            vec3 base_normal = normalize(tan_to_obj * UnpackTanNormal(base_normalmap));
                        #else
                            vec3 base_normal = UnpackObjNormalV3(base_normalmap.xyz);
                        #endif

                        vec3 base_bitangent = normalize(cross(base_normal,tan_to_obj[0]));
                        vec3 base_tangent = normalize(cross(base_bitangent,base_normal));
                        base_bitangent *= 1.0 - step(dot(base_bitangent, tan_to_obj[1]),0.0) * 2.0;

                        {
                            if(GetInstancedModelScale(instance_id)[0] < 0.0){
                                base_tangent[0] *= -1.0;
                                base_bitangent[0] *= -1.0;
                                base_normal[0] *= -1.0;
                            }

                            if(GetInstancedModelScale(instance_id)[1] < 0.0){
                                base_tangent[1] *= -1.0;
                                base_bitangent[1] *= -1.0;
                                base_normal[1] *= -1.0;
                            }

                            if(GetInstancedModelScale(instance_id)[2] < 0.0){
                                base_tangent[2] *= -1.0;
                                base_bitangent[2] *= -1.0;
                                base_normal[2] *= -1.0;
                            }
                        }
                    #endif

                    #if defined(TERRAIN) && !defined(DEPTH_ONLY)
                        land_up = base_normal.y;
                        #if defined(ROUGH_GROUND)
                            float rough_seen = RoughSeen(world_vert.xz, cam_pos.xz, rough_at);
                            if (rough_seen > 0.0) {
                                vec4 rough_here = RoughMap(world_vert.xz, rough_at);
                                base_normal = normalize(base_normal - vec3(rough_here.z, 0.0, rough_here.w) * (rough_seen * max(base_normal.y, 0.2)));
                                base_bitangent = normalize(cross(frag_tangent, base_normal));
                                base_tangent = normalize(cross(base_normal, base_bitangent));
                                rough_hollow = rough_seen * RoughHollow(world_vert.xz, rough_here.y, rough_at);
                                rough_low = rough_seen * (1.0 - 2.0 * clamp(rough_here.y / 0.03, 0.0, 1.0));
                            }
                        #endif
                        land_n = base_normal;
                    #endif
                    ws_from_ns = mat3(base_tangent,
                        base_bitangent,
                        base_normal);

                    #if defined(PBR) && !defined(DEPTH_ONLY) && !defined(TERRAIN) && !defined(AXIS_UV) && !defined(AXIS_BLEND) && !defined(NO_DETAILMAPS) && !defined(SCANNED_ROCK)

                        {
                            // Overgrowth Online (user 12-21): parallax, by Astra (handoff_codex/parallax_answer.md). The layers' heights
                            // (their material maps' alpha, 1 the top), blended by the weight map; the line of sight taken into base UV
                            // exactly through the screen derivatives (the vertex shader's V flip, stretch, mirroring, instance scale)
                            // Maximum physical relief in metres.
                            const float H = 0.08;

                            float r2 = dot(ws_vertex, ws_vertex);

                            // Missing material maps represent a flat surface at the top.
                            // Their contribution to depth is therefore zero.
                            vec4 w = weight_map * step(vec4(0.0), pbr_layer_maps);

                            // No height fetches or ray setup outside 15 metres.
                            if (r2 < 225.0 && r2 > 1e-12 &&
                                any(greaterThan(w, vec4(0.0)))) {

                                // Geometric surface normal and area of the derivative
                                // parallelogram in world space.
                                vec3 a = cross(pomPx, pomPy);
                                float a2 = dot(a, a);
                                float scale2 = dot(pomPx, pomPx) * dot(pomPy, pomPy);

                                // Reject degenerate or numerically unstable geometry.
                                if (a2 > max(1e-30, 1e-8 * scale2)) {

                                    float invArea = inversesqrt(a2);
                                    vec3 n = a * invArea;

                                    // Camera -> surface, continuing into the material.
                                    vec3 d = ws_vertex * inversesqrt(r2);

                                    // Independent of the orientation of screen-space Y
                                    // and of the triangle's winding.
                                    float c = min(abs(dot(n, d)), 1.0);

                                    if (c > 0.25) {

                                        // Full effect at ordinary angles and nearby.
                                        // Smoothly remove it at grazing angles and distance.
                                        float fade = smoothstep(0.25, 0.60, c)
                                                   * (1.0 - smoothstep(10.0, 15.0, sqrt(r2)));

                                        // True ray length is H / cos(theta).
                                        // Bound lateral travel to 1.5 * H before fading.
                                        float sn = sqrt(max(0.0, 1.0 - c * c));
                                        float rayLen = H * fade / max(c, sn / 1.5);

                                        // Inverse of the surface's world-space
                                        // screen derivative basis.
                                        //
                                        // q expresses one metre along the viewing ray
                                        // in the surface's screen derivative coordinates.
                                        vec2 q = vec2(
                                            dot(d, cross(pomPy, n)),
                                            dot(d, cross(n, pomPx))
                                        ) * invArea;

                                        // Exact base-UV displacement for the entire ray.
                                        // Preserves UV density, skew, mirroring and scale.
                                        vec2 delta = (pomDx * q.x + pomDy * q.y) * rayLen;

                                        vec4 s = GetInstancedDetailScale(instance_id);

                                        // Continuous sampling rate avoids abrupt changes
                                        // between integer step counts as the camera moves.
                                        float intervals = mix(
                                            20.0, 8.0, smoothstep(0.50, 1.0, c)
                                        );

                                        // t = 0 at the original surface.
                                        // t = 1 at maximum depth.
                                        float t = 0.0;

                                        float lo = 0.0;
                                        float hi = 1.0;
                                        float fLo = 0.0;
                                        float fHi = 0.0;

                                        // -1 means coarse marching.
                                        // 0..3 means refining the first crossing.
                                        int refine = -1;

                                        // At most 21 coarse samples, including t=0,
                                        // followed by three binary refinements.
                                        for (int k = 0; k < 24; ++k) {

                                            vec2 uv = base_tex_coords + delta * t;

                                            // Blended normalized depth at this UV.
                                            float surface = 0.0;

                                            for (int i = 0; i < 4; ++i) {
                                                if (w[i] > 0.0) {
                                                    float h = textureGrad(
                                                        tex25,
                                                        vec3(uv * s[i], pbr_layer_maps[i]),
                                                        pomDx * s[i],
                                                        pomDy * s[i]
                                                    ).a;

                                                    surface += w[i] * (1.0 - h);
                                                }
                                            }

                                            // Positive: the ray is above the surface.
                                            // Negative: the ray is inside the surface.
                                            float f = clamp(surface, 0.0, 1.0) - t;

                                            // Includes a surface at the very top.
                                            if (f == 0.0) {
                                                break;
                                            }

                                            if (f > 0.0) {
                                                lo = t;
                                                fLo = f;
                                            } else {
                                                hi = t;
                                                fHi = f;

                                                if (refine < 0) {
                                                    refine = 0;
                                                }
                                            }

                                            if (refine < 0) {
                                                // Compute from the origin each time.
                                                // Always sample the bottom if necessary.
                                                t = min(float(k + 1) / intervals, 1.0);
                                            } else if (refine < 3) {
                                                // Bisect the bracketed intersection.
                                                t = 0.5 * (lo + hi);
                                                ++refine;
                                            } else {
                                                // Final linear interpolation of the
                                                // signed distances across the crossing.
                                                t = mix(lo, hi, fLo / (fLo - fHi));
                                                break;
                                            }
                                        }

                                        // All four tiling layers share the same hit point.
                                        base_tex_coords += delta * t;

                                        // (Overgrowth Online, user 12-21: the sun's shadow inside the relief, Astra's way: from
                                        // the hit up toward the sun, through the same exact UV mapping, to the top of the relief;
                                        // where the blended surface stands above that line, the sun is partly shut out)
                                        vec3 out_n = dot(n, d) < 0.0 ? n : -n;  // (the side the eye is on)
                                        vec3 to_sun = normalize(ws_light);
                                        float sun_up = dot(to_sun, out_n);
                                        float relief = rayLen * c;  // (metres the march's depth 1 stands for)
                                        if (sun_up > 0.05 && t > 0.0 && relief > 0.0001) {
                                            const int kSunSteps = 6;
                                            // world metres along the sun's line to climb from the hit to the top, a lateral reach
                                            // of at most 3 times the relief when the sun is low
                                            float climb = t * relief / max(sun_up, 0.32);
                                            vec2 sun_uv = (pomDx * dot(to_sun, cross(pomPy, n)) + pomDy * dot(to_sun, cross(n, pomPx))) * invArea * climb;
                                            float shut = 0.0;
                                            for (int k = 1; k <= kSunSteps; ++k) {
                                                float along = float(k) / float(kSunSteps);
                                                vec2 at = base_tex_coords + sun_uv * along;
                                                float surface_depth = 0.0;
                                                for (int i = 0; i < 4; ++i) {
                                                    if (w[i] > 0.0) {
                                                        surface_depth += w[i] * (1.0 - textureGrad(tex25, vec3(at * s[i], pbr_layer_maps[i]), pomDx * s[i], pomDy * s[i]).a);
                                                    }
                                                }
                                                float line_depth = t * (1.0 - along);
                                                shut = max(shut, clamp((line_depth - surface_depth - 0.02) * 10.0, 0.0, 1.0));
                                            }
                                            pomSunVisibility = mix(1.0, 0.35, shut * fade);
                                        }
                                    }
                                }
                            }
                        }

                    #endif

                    #if defined(AXIS_BLEND) && !defined(TERRAIN) && !defined(AXIS_UV)
                        float axis_blend_scale = 0.15;
                        {
                            vec3 rotated_base_normal = quat_mul_vec3(GetInstancedModelRotationQuat(instance_id), base_normal);
                            float temp = 2;
                            weight_map[0] = pow(abs(rotated_base_normal.x),temp);
                            weight_map[1] = pow(max(0.0, rotated_base_normal.y),temp);
                            weight_map[2] = pow(abs(rotated_base_normal.z),temp);
                            weight_map[3] = max(0.0, -rotated_base_normal.y);
                            float total = weight_map[0] + weight_map[1] + weight_map[2] + weight_map[3];
                            weight_map /= total;
                        }
                    #endif

                    vec3 ws_normal;
                    vec4 normalmap;
                    #if defined(SCANNED_ROCK)
                        RockSeen rock;
                    #endif

                    {
                        #if defined(TERRAIN)
                            normalmap = vec4(0.0);

                            if(detail_fade < 1.0){
                                for(int i=0; i<4; ++i){
                                    if(weight_map[i] > 0.0){
                                        #if defined(SAND_GRAINS)
                                            if (i == 3 && sand_map.w > 0.0) {
                                                normalmap += SandGrainsNormal(detail_normal, detail_coords * LAYER_TILES(i), groundDx * LAYER_TILES(i), groundDy * LAYER_TILES(i), world_vert.xz) * weight_map[i];
                                                continue;
                                            }
                                        #endif
                                        normalmap += textureGrad(
                                            detail_normal, vec3(detail_coords * LAYER_TILES(i), i),
                                            groundDx * LAYER_TILES(i), groundDy * LAYER_TILES(i)
                                        ) * weight_map[i];
                                    }
                                }
                            }
                        #elif defined(SCANNED_ROCK)
                            normalmap = vec4(0.5, 0.5, 1.0, 0.0);
                        #elif defined(AXIS_UV)
                            normalmap = vec4(0.0);

                            if(detail_fade < 1.0){
                                vec2 temp_uv;
                                temp_uv = base_tex_coords;
                                temp_uv.x *= abs(dot(GetInstancedModelScale(instance_id), base_tangent));
                                temp_uv.y *= abs(dot(GetInstancedModelScale(instance_id), base_bitangent));

                                for(int i=0; i<4; ++i){
                                    if(weight_map[i] > 0.0){
                                        normalmap += texture(detail_normal, vec3(temp_uv, detail_normal_indices[i])) * weight_map[i];
                                    }
                                }
                            }
                        #elif defined(AXIS_BLEND)
                            normalmap = vec4(0.0);

                            if(detail_fade < 1.0){
                                for(int i=0; i<4; ++i){
                                    if(weight_map[i] > 0.0){
                                        vec2 axis_coord;

                                        if(i==0){
                                            axis_coord = world_vert.zy;
                                        } else if(i==2){
                                            axis_coord = world_vert.xy;
                                        } else {
                                            axis_coord = world_vert.xz;
                                        }

                                        axis_coord *= axis_blend_scale;
                                        normalmap += texture(detail_normal, vec3(axis_coord, detail_normal_indices[i])) * weight_map[i];
                                    }
                                }
                            }
                        #else
                            normalmap = vec4(0.0);

                            if(detail_fade < 1.0){
                                // TODO: would it be possible to reduce this to two samples by using the tex coord z to interpolate?
                                for(int i=0; i<4; ++i){
                                    if(weight_map[i] > 0.0){
                                        float s = GetInstancedDetailScale(instance_id)[i];  // (gradients of the undisplaced surface: parallax)
                                        normalmap += textureGrad(detail_normal, vec3(base_tex_coords * s, detail_normal_indices[i]), pomDx * s, pomDy * s) * weight_map[i];
                                    }
                                }
                            }
                        #endif

                        normalmap.xyz = UnpackTanNormal(normalmap);


                        normalmap.xyz = mix(normalmap.xyz,vec3(0.0,0.0,1.0),detail_fade);

                        #if defined(NO_DETAILMAPS)
                            normalmap.xyz = vec3(0.0,0.0,1.0);
                        #endif

                        #if defined(TERRAIN)
                            ws_normal = ws_from_ns * normalmap.xyz;
                        #else
                            ws_normal = normalize(quat_mul_vec3(GetInstancedModelRotationQuat(instance_id), ws_from_ns * normalmap.xyz));
                        #endif
                        #if defined(SCANNED_ROCK)
                        {
                            // (Overgrowth Online: a scan by the place in the world; a big model made small is a stone)
                            vec3 rock_size = abs(GetInstancedModelScale(instance_id));
                            rock = LookAtRock(world_vert, ws_normal, max(rock_size.x, max(rock_size.y, rock_size.z)) < 0.6 ? kRockStone : kRockFace, length(ws_vertex));
                            ws_normal = rock.n;
                        }
                        #endif
                    }

                    // Get color
                    vec4 base_color = meshColor;

                    #if !defined(KEEP_SPEC)
                        base_color.a = 0.0;
                    #endif

                    vec4 tint;

                    #if !defined(SCANNED_ROCK)
                    {
                        vec4 average_color = avg_color0 * weight_map[0] +
                        avg_color1 * weight_map[1] +
                        avg_color2 * weight_map[2] +
                        avg_color3 * weight_map[3];
                        average_color = max(average_color, vec4(0.01));
                        tint = base_color / average_color;

                        #if defined(TERRAIN)
                            tint[3] = 1.0;
                            base_color[3] = average_color[3];
                        #endif
                    }
                    #endif

                    #if defined(TERRAIN)
                        colormap = vec4(0.0);

                        #if defined(NATURAL)
                        if(detail_fade < 1.0){
                            // Overgrowth Online: where two grounds meet, the higher parts of each stand out of the other
                            // (stones through turf, leaves in hollows) instead of one fading over the other; and the same
                            // texture much larger breaks up its own repeats
                            float sum = 0.0;
                            for(int i=0; i<4; ++i){
                                if(weight_map[i] > 0.0){
                                    vec3 average = max((i == 0 ? avg_color0 : i == 1 ? avg_color1 : i == 2 ? avg_color2 : avg_color3).xyz, vec3(0.01));
                                    vec2 at = detail_coords * LAYER_TILES(i), at_dx = groundDx * LAYER_TILES(i), at_dy = groundDy * LAYER_TILES(i);
                                    vec4 near_one = textureGrad(
                                        detail_color,
                                        vec3(at, detail_color_indices[i]),
                                        at_dx, at_dy
                                    );
                                    #if defined(SAND_GRAINS)
                                        if (i == 3 && sand_map.w > 0.0) {
                                            near_one = SandGrains(detail_color, detail_color_indices[i], at, at_dx, at_dy, world_vert.xz);
                                        }
                                    #endif

                                    vec3 far_one = textureGrad(
                                        detail_color,
                                        vec3(at.yx * 0.137 + 0.31, detail_color_indices[i]),
                                        at_dx.yx * 0.137,
                                        at_dy.yx * 0.137
                                    ).xyz;
                                    float height = clamp(dot(near_one.xyz, vec3(0.3, 0.6, 0.1)) / dot(average, vec3(0.3, 0.6, 0.1)), 0.2, 2.2);
                                    float meeting = 4.0 * weight_map[i] * (1.0 - weight_map[i]);
                                    float share = weight_map[i] * mix(1.0, height * height, clamp(meeting, 0.0, 1.0));
                                    near_one.xyz *= mix(vec3(1.0), clamp(far_one / average, vec3(0.45), vec3(1.7)), 0.45);
                                    colormap += near_one * share;
                                    sum += share;
                                }
                            }
                            colormap /= max(sum, 0.001);
                        }
                        #else
                        if(detail_fade < 1.0){
                            for(int i=0; i<4; ++i){
                                if(weight_map[i] > 0.0){
                                    colormap += textureGrad(
                                        detail_color,
                                        vec3(detail_coords * LAYER_TILES(i), detail_color_indices[i]),
                                        groundDx * LAYER_TILES(i), groundDy * LAYER_TILES(i)
                                    ) * weight_map[i];
                                }
                            }
                        }
                        #endif
                    #elif defined(SCANNED_ROCK)
                        colormap = vec4(base_color.xyz * rock.shade, base_color.a);
                    #elif defined(AXIS_UV)
                        colormap = vec4(0.0);

                        if(detail_fade < 1.0){
                            vec2 temp_uv;
                            temp_uv = base_tex_coords;
                            temp_uv.x *= abs(dot(GetInstancedModelScale(instance_id), base_tangent));
                            temp_uv.y *= abs(dot(GetInstancedModelScale(instance_id), base_bitangent));

                            for(int i=0; i<4; ++i){
                                if(weight_map[i] > 0.0){
                                    colormap += texture(detail_color, vec3(temp_uv, detail_color_indices[i])) * weight_map[i];
                                }
                            }
                        }
                    #elif defined(AXIS_BLEND)
                        colormap = vec4(0.0);

                        if(detail_fade < 1.0){
                            for(int i=0; i<4; ++i){
                                vec2 axis_coord;

                                if(i==0){
                                    axis_coord = world_vert.zy;
                                } else if(i==2){
                                    axis_coord = world_vert.xy;
                                } else {
                                    axis_coord = world_vert.xz;
                                }

                                axis_coord *= axis_blend_scale;

                                if(weight_map[i] > 0.0){
                                    colormap += texture(detail_color, vec3(axis_coord, detail_color_indices[i])) * weight_map[i];
                                }
                            }
                        }
                    #else
                        colormap = vec4(0.0);

                        if(detail_fade < 1.0){
                            for(int i=0; i<4; ++i){
                                if(weight_map[i] > 0.0){
                                    float s = GetInstancedDetailScale(instance_id)[i];
                                    colormap += textureGrad(detail_color, vec3(base_tex_coords * s, detail_color_indices[i]), pomDx * s, pomDy * s) * weight_map[i];
                                }
                            }
                        }
                    #endif

                    #if !defined(SCANNED_ROCK)
                        colormap = mix(colormap * tint, base_color, detail_fade);
                    #endif
                    #if defined(TERRAIN) && defined(NATURAL)
                        // (the soil between the blades is in their shade; farther off, where they thin out, it is the field)
                        colormap.xyz *= mix(vec3(1.0), vec3(0.70, 0.62, 0.60), weight_map[0] * (1.0 - smoothstep(16.0, 46.0, length(ws_vertex))));
                        {
                            // (beyond the last grass that is drawn the field goes on in tussocks: by the place in the world, each
                            // size gone before it would be smaller than a pixel)
                            float step_ = max(length(dFdx(world_vert.xz)), length(dFdy(world_vert.xz)));
                            float tussock = 0.40 * noise(world_vert.xz * 0.16) + 0.65 * noise(world_vert.xz * 0.6) * (1.0 - smoothstep(0.5, 1.5, step_))
                                          + 0.80 * noise(world_vert.xz * 1.9) * (1.0 - smoothstep(0.16, 0.5, step_));
                            tussock *= smoothstep(12.0, 42.0, length(ws_vertex)) * (weight_map[0] + 0.5 * weight_map[2]);
                            #if defined(FAR_MEADOW)
                                meadow_share = weight_map[0] * smoothstep(far_meadow.z, far_meadow.w, length(ws_vertex));
                                tussock *= 1.0 - meadow_share;
                            #endif
                            colormap.xyz *= max(vec3(0.3), 1.0 + vec3(0.52, 0.46, 0.38) * tussock);
                        }
                        #if defined(FAR_MEADOW)
                            vec2 meadow_dx = dFdx(world_vert.xz), meadow_dy = dFdy(world_vert.xz);
                            if (meadow_share > 0.01) {
                                // (the land where its grass is no longer drawn: a turf that stands on it)
                                MeadowSeen turf = LookAtMeadow(world_vert.xz, normalize(land_n), normalize(ws_vertex), ws_light, meadow_dx, meadow_dy);
                                colormap.xyz = mix(colormap.xyz, GrassTone(base_color.xyz, base_color.xyz, turf.up, turf.drift, 0.0), meadow_share);
                                meadow_lit = turf.lit;
                            }
                        #endif
                    #endif

                    #if defined(NO_DETAILMAPS)
                        colormap = base_color;
                    #endif

                    #if !defined(TERRAIN)
                        colormap.xyz = mix(colormap.xyz,colormap.xyz*instance_color_tint.xyz,color_tint_alpha);
                    #endif

                    colormap.a = min(1.0, max(0.0,colormap.a));

                    #if defined(NATURAL) && !defined(TERRAIN)
                    {
                        // Overgrowth Online: the rocks cliffs are built of. One rock over many pieces: broad changes of
                        // tone and dark streaks where rain runs down, both by the place in the world, so the same model
                        // twice doesn't show; turf on ledges and tops, moss on the faces the sun never reaches
                        float broad = noise(world_vert.xz * 0.045 + world_vert.y * 0.03);
                        float fine = noise(world_vert.xz * 0.9 + world_vert.y * 0.7);
                        float along = world_vert.x * 0.8 - world_vert.z * 0.6;
                        float streak = noise(vec2(along * 0.55, world_vert.y * 0.035)) * 0.6 + noise(vec2(along * 1.7, world_vert.y * 0.09)) * 0.4;
                        float steep = 1.0 - clamp(ws_normal.y, 0.0, 1.0);
                        colormap.xyz = RockTone(colormap.xyz);
                        colormap.xyz *= vec3(0.90, 0.87, 0.82) * (1.0 + 0.22 * broad);
                        colormap.xyz *= 1.0 - 0.42 * smoothstep(0.10, 0.75, streak) * smoothstep(0.35, 0.8, steep);
                        float grain = clamp(dot(colormap.xyz, vec3(0.3, 0.6, 0.1)) / 0.13, 0.4, 1.8);
                        float shade = smoothstep(0.15, -0.55, dot(normalize(ws_normal.xz + vec2(0.0001)), normalize(ws_light.xz)));
                        float moss = shade * smoothstep(-0.15, 0.55, broad + 0.6 * fine) * 0.55;
                        vec3 moss_color = vec3(0.034, 0.046, 0.012), turf_color = vec3(0.047, 0.066, 0.013);
                        #if defined(PBR)
                            // (in winter the turf is dead, the moss dull)
                            moss_color = mix(moss_color, vec3(0.040, 0.040, 0.020), snow_now.w);
                            turf_color = mix(turf_color * mix(vec3(1.0), vec3(1.03, 1.07, 0.86), season_now.x), vec3(0.076, 0.066, 0.022), 0.55 * season_now.y + 0.35 * season_now.z);
                            turf_color = mix(turf_color, vec3(0.082, 0.064, 0.036), snow_now.w);
                        #endif
                        colormap.xyz = mix(colormap.xyz, moss_color * grain, moss);
                        float turf = smoothstep(0.60, 0.80, ws_normal.y + 0.14 * fine + 0.06 * broad);
                        #if defined(PBR)
                            pbr_cover = max(moss, turf);
                            mossy = moss;
                        #endif
                        colormap.xyz = mix(colormap.xyz, turf_color * mix(1.0, grain, 0.5), turf);
                    }
                    #endif

                    /*//colormap.xyz = mix(colormap.xyz, vec3(1.0,0.0,0.0), weight_map[1]);
                    out_color.xyz = colormap.xyz;
                    out_color.a = 1.0;

                    return;
                    */

                    //colormap.a = mix(colormap.a, 1.0, weight_map[1]);
                    /*float a = avg_color0.a;
                    float b = texture(detail_color, vec3(detail_coords, detail_color_indices[0])).a;
                    float val = mix(a, b, sin(time)*0.5+0.5);
                    out_color.xyz = vec3(val);
                    out_color.a = 1.0;

                    return;*/
                #elif defined(ITEM)
                    #if defined(TEXEL_DENSITY_VIZ)
                        int max_res[2];
                        max_res[0] = max(textureSize(tex0,0)[0], textureSize(tex1,0)[0]);
                        max_res[1] = max(textureSize(tex0,0)[1], textureSize(tex1,0)[1]);
                        out_color.xyz = vec3((int(tc0[0] * max_res[0] / 32.0)+int(tc0[1] * max_res[1] / 32.0))%2);

                        return;
                    #endif

                    float blood_amount, wetblood;
                    vec4 blood_texel = textureLod(blood_tex, tc0, 0.0);
                    blood_amount = min(blood_texel.r*5.0, 1.0);
                    wetblood = max(0.0,blood_texel.g*1.4-0.4);

                    vec4 normalmap = texture(tex1,tc0);

                    #if !defined(TANGENT)
                        vec3 os_normal = UnpackObjNormal(normalmap);
                        vec3 ws_normal = model_rotation_mat * os_normal;
                    #else
                        vec3 unpacked_normal = UnpackTanNormal(normalmap);
                        //vec3 world_dx = dFdx(world_vert);
                        //vec3 world_dy = dFdy(world_vert);
                        //vec3 ws_normal = normalize(cross(world_dx, world_dy));
                        vec3 ws_normal = model_rotation_mat * frag_normal;
                        mat3 cotangent_frame = cotangent_frame(ws_normal, normalize(world_vert - cam_pos), tc0);
                        ws_normal = cotangent_frame * unpacked_normal;
                    #endif

                    ws_normal = normalize(ws_normal);
                    colormap.xyz *= mix(vec3(1.0),color_tint,normalmap.a);

                    /*
                    out_color.xyz = ws_normal;
                    out_color.a = 1.0;

                    return;
                    */

                    normalmap.a = mix(normalmap.a, 1.0, blood_amount * 0.5);
                    //CALC_BLOOD_ON_COLOR_MAP
                #elif defined(CHARACTER)
                    #if defined(TEXEL_DENSITY_VIZ)
                        int max_res[2];
                        max_res[0] = max(textureSize(color_tex,0)[0], textureSize(normal_tex,0)[0]);
                        max_res[1] = max(textureSize(color_tex,0)[1], textureSize(normal_tex,0)[1]);
                        out_color.xyz = vec3((int(morphed_tex_coord[0] * max_res[0] / 32.0)+int(morphed_tex_coord[1] * max_res[1] / 32.0))%2);

                        return;
                    #endif

                    // Reconstruct third bone axis
                    vec3 concat_bone3 = cross(concat_bone1, concat_bone2);

                    float blood_amount, wetblood;
                    vec4 blood_texel = textureLod(blood_tex, vec2(tex_coord[0], 1.0-tex_coord[1]), 0.0);
                    ReadBloodTex(blood_tex, vec2(tex_coord[0], 1.0-tex_coord[1]), blood_amount, wetblood);

                    /*
                    out_color.xyz = vec3(blood_texel);
                    out_color.a = 1.0;

                    return;
                    */

                    vec2 tex_offset = vec2(pow(blood_texel.g, 8.0)) * 0.001;

                    // Get world space normal
                    vec4 normalmap = texture(normal_tex, tex_coord + tex_offset);
                    #if defined(TANGENT)
                        vec3 unpacked_normal = UnpackTanNormal(normalmap);
                        vec3 unrigged_normal = tan_to_obj * unpacked_normal;
                    #else
                        vec3 unrigged_normal = UnpackObjNormal(normalmap);
                    #endif
                    vec3 ws_normal = normalize(concat_bone1 * unrigged_normal.x +
                        concat_bone2 * unrigged_normal.y +
                        concat_bone3 * unrigged_normal.z);

                    vec4 colormap = texture(color_tex, morphed_tex_coord + tex_offset);
                    vec4 tintmap = texture(tint_map, morphed_tex_coord + tex_offset);
                    float tint_total = max(1.0, tintmap[0] + tintmap[1] + tintmap[2] + tintmap[3]);
                    tintmap /= tint_total;
                    vec3 tint_mult = mix(vec3(0.0), tint_palette[0], tintmap.r) +
                    mix(vec3(0.0), tint_palette[1], tintmap.g) +
                    mix(vec3(0.0), tint_palette[2], tintmap.b) +
                    mix(vec3(0.0), tint_palette[3], tintmap.a) +
                    mix(vec3(0.0), tint_palette[4], 1.0-(tintmap.r+tintmap.g+tintmap.b+tintmap.a));
                    colormap.xyz *= tint_mult;
                    #if defined(FUR_SHELL)
                        colormap.xyz = FurColor(colormap.xyz, fur_up, fur_id, fur_told);
                        vec3 fur_skin_n = ws_normal;  // (a hair faces every way about itself: its light is the skin's, turned a little to its own side)
                        ws_normal = normalize(ws_normal + (FurSpot(fur_id) - 0.5) * (0.36 * fur_told) + normalize(fur_along) * 0.25);
                    #endif

                    CALC_BLOOD_ON_COLOR_MAP
                #else
                    #if defined(TEXEL_DENSITY_VIZ)
                        int max_res[2];
                        max_res[0] = max(textureSize(tex0,0)[0], textureSize(tex1,0)[0]);
                        max_res[1] = max(textureSize(tex0,0)[1], textureSize(tex1,0)[1]);
                        out_color.xyz = vec3((int(tc0[0] * max_res[0] / 32.0)+int(tc0[1] * max_res[1] / 32.0))%2);
                        out_color.a = 1.0;

                        return;
                    #endif

                    #if defined(WATER)
                        vec3 base_ws_normal;
                        vec3 base_water_offset;
                        #if defined(BROOK)
                            vec2 brook_at;
                            float brook_fall, brook_speed, brook_lod;
                            float brook_river;  // (0 at its mouth, where it is river water: the same waves and colour, 1 from 8 m up it)
                        #endif
                        float water_depth = LinearizeDepth(gl_FragCoord.z);
                        #if defined(LIVE_WATER)
                            #if !defined(BROOK)
                            {
                                // (about the camera the fine mesh stands in for the map's own)
                                vec2 off = abs(world_vert.xz - water_grid.xy);
                                bool near_by = max(off.x, off.y) < water_grid.z * 0.995 && water_map.z > 0.0;
                                if (near_by != (water_grid.w > 0.5) || (near_by && WaterMap(world_vert.xz).y < -5.6)) {
                                    discard;
                                }
                            }
                            #endif
                            WaterHere water_here = WaterLook(world_vert.xz, length(ws_vertex));
                            #if defined(BROOK)
                            // (it goes on over the lake it runs into. Where that is frozen it ends at the ice, with a melted edge; it was
                            // an open sheet with straight sides on it, user 12-25)
                            float brook_frozen = 0.0;
                            if (water_here.ice > 0.0) {
                                vec4 brook_lake = WaterMap(world_vert.xz);
                                float ragged = WaterNoise(world_vert.xz * 1.6);
                                brook_frozen = water_here.ice * smoothstep(-0.5, 0.3, brook_lake.y + 0.5 * ragged) * smoothstep(0.17, 0.07, world_vert.y - brook_lake.x + 0.05 * ragged);
                                if (brook_frozen > 0.5) {
                                    discard;
                                }
                                water_here.ice *= smoothstep(0.0, 0.5, brook_frozen);
                            }
                            #endif
                        #endif
                    #endif

                    #if defined(TANGENT)
                        vec3 ws_normal;

                        #ifdef POM_SINGLE
                            vec4 normalmap = textureGrad(
                                normal_tex, base_tex_coords, pomDx, pomDy
                            );
                        #else
                            vec4 normalmap = texture(normal_tex,tc0);
                        #endif

                        {
                            vec3 unpacked_normal = UnpackTanNormal(normalmap);
                            #if defined(TURNED)
                                unpacked_normal = vec3(0.0, 0.0, 1.0);  // (see above)
                            #endif

                            #if defined(WATER)
                                vec3 tint = instance_color_tint.xyz;
                                float sample_height[3];
                                float eps = 0.015 / tint[1];
                                vec2 water_uv = world_vert.xz * 0.2;
                                vec4 proj_test_point = (projection_view_mat * vec4(world_vert, 1.0));
                                proj_test_point /= proj_test_point.w;
                                proj_test_point.xy += vec2(1.0);
                                proj_test_point.xy *= 0.5;

                                #if !defined(SIMPLE_WATER)
                                    float old_depth = LinearizeDepth(textureLod(tex18, proj_test_point.xy, 0.0).r);
                                #endif

                                #if defined(BROOK)
                                    brook_at = vec2(tc0.x, 1.0 - tc0.y);
                                    vec3 brook_up = normalize(quat_mul_vec3(GetInstancedModelRotationQuat(instance_id), tan_to_obj[2]));
                                    brook_fall = sqrt(max(0.0, 1.0 - brook_up.y * brook_up.y)) / max(0.1, brook_up.y);
                                    brook_speed = 0.35 + 2.1 * sqrt(min(brook_fall, 1.2));
                                    float brook_rough = mix(0.80, 2.4, smoothstep(0.02, 0.45, brook_fall));
                                    eps = 0.04;
                                    // (seen from afar its ripples are finer than a pixel: the pattern's smaller copies)
                                    brook_lod = clamp(log2(max(0.0001, length(fwidth(brook_at)) * 0.7 * float(textureSize(tex0, 0).x))), 0.0, 8.0);
                                    sample_height[0] = BrookHeight(brook_at, brook_speed, brook_rough, brook_lod);
                                    sample_height[1] = BrookHeight(brook_at + vec2(eps, 0.0), brook_speed, brook_rough, brook_lod);
                                    sample_height[2] = BrookHeight(brook_at + vec2(0.0, eps), brook_speed, brook_rough, brook_lod);
                                    brook_river = smoothstep(2.0, 8.0, brook_at.y);
                                #else
                                sample_height[0] = GetWaterHeight(water_uv, tint);
                                sample_height[1] = GetWaterHeight(water_uv + vec2(eps, 0.0), tint);
                                sample_height[2] = GetWaterHeight(water_uv + vec2(0.0, eps), tint);
                                #endif
                                unpacked_normal.x = sample_height[1] - sample_height[0];
                                unpacked_normal.y = sample_height[2] - sample_height[0];
                                unpacked_normal.z = eps;
                                // Overgrowth Online: as rough as the wind makes it, and rings where drops fall
                                unpacked_normal.xy *= WindOnWater(world_vert.xz);
                                if (weather_ground.z > 0.0 && length(ws_vertex) < 30.0) {
                                    unpacked_normal.xy += RainRings(world_vert.xz, weather_ground.z) * eps * 0.40 * smoothstep(30.0, 12.0, length(ws_vertex));
                                }
                                #if defined(BROOK)
                                    // (where it runs into the river it lies over the river's own sheet; whichever was drawn
                                    // last showed, a straight edge across, user 12-21: there it is the river's water, its
                                    // waves where they lie in the world, in this surface's own directions)
                                    if (brook_river < 1.0) {
                                        vec4 brook_q = GetInstancedModelRotationQuat(instance_id);
                                        vec3 brook_t = normalize(quat_mul_vec3(brook_q, tan_to_obj[0]));
                                        vec3 brook_b = normalize(quat_mul_vec3(brook_q, tan_to_obj[1]));
                                        vec3 brook_n = normalize(quat_mul_vec3(brook_q, tan_to_obj[2]));
                                        float river_eps = 0.015 / tint[1];
                                        float river_h = GetWaterHeight(water_uv, tint);
                                        vec3 river = normalize(vec3(GetWaterHeight(water_uv + vec2(river_eps, 0.0), tint) - river_h, river_eps,
                                                                    GetWaterHeight(water_uv + vec2(0.0, river_eps), tint) - river_h));
                                        #if defined(LIVE_WATER)
                                            river = normalize(vec3(-water_here.slope.x, 1.0, -water_here.slope.y));
                                        #endif
                                        vec3 river_here = vec3(dot(river, brook_t), dot(river, brook_b), dot(river, brook_n));
                                        unpacked_normal = mix(river_here, normalize(unpacked_normal), brook_river);
                                    }
                                #endif

                                base_water_offset = normalize(unpacked_normal);

                                #if !defined(SIMPLE_WATER)
                                    if(gl_FrontFacing){
                                        #if !defined(BROOK) && !defined(LIVE_WATER)  // (it is a hand deep: this kept it from its banks)
                                            water_depth += abs(base_water_offset.y)/(1.0+abs(normalize(ws_vertex).y));
                                        #endif

                                        #if defined(SWAMP) || defined(RAINY) || defined(SWAMP2)
                                            water_depth += noise(world_vert.xz*20)*0.02;
                                        #endif

                                        if(water_depth > old_depth){
                                            discard;
                                        }
                                    }
                                #endif

                                #if defined(ALBEDO_ONLY)
                                    if(base_water_offset[0] < 0.0 || base_water_offset[1] < 0.0){
                                        discard;
                                    } else {
                                        out_color = vec4(vec3(0.4), 1.0);

                                        return;
                                    }
                                #endif

                                base_ws_normal = normalize(quat_mul_vec3(GetInstancedModelRotationQuat(instance_id), tan_to_obj * vec3(0,0,1)));
                            #endif

                            ws_normal = normalize(quat_mul_vec3(GetInstancedModelRotationQuat(instance_id), tan_to_obj * unpacked_normal));

                            #if defined(LIVE_WATER)
                                #if defined(BROOK)
                                    ws_normal = normalize(ws_normal - vec3(water_here.slope.x, 0.0, water_here.slope.y) * brook_river);
                                #else
                                    if (weather_ground.z > 0.0 && length(ws_vertex) < 30.0 && water_here.ice < 0.5) {
                                        water_here.slope += RainRings(world_vert.xz, weather_ground.z) * 0.40 * smoothstep(30.0, 12.0, length(ws_vertex));
                                    }
                                    ws_normal = normalize(vec3(-water_here.slope.x, 1.0, -water_here.slope.y));
                                #endif
                            #endif
                            #if defined(WATER)
                                //ws_normal = vec3(0,1,0);
                                //ws_normal = normalize(vec3(unpacked_normal.x, unpacked_normal.z, unpacked_normal.y));
                            #endif
                        }
                    #else
                        #ifdef POM_SINGLE
                            vec4 normalmap = textureGrad(
                                tex1, base_tex_coords, pomDx, pomDy
                            );
                        #else
                            vec4 normalmap = texture(tex1,tc0);
                        #endif

                        vec3 os_normal = UnpackObjNormal(normalmap);
                        vec3 ws_normal = quat_mul_vec3(GetInstancedModelRotationQuat(instance_id), os_normal);
                    #endif
                    #if defined(CARD)
                        ws_normal = card.normal;
                    #endif

                    #if defined(SCANNED_ROCK)
                        // (Overgrowth Online: loose stones. Theirs is their shape and whether they are light or dark, the scan's the stone)
                        RockSeen rock = LookAtRock(world_vert, normalize(ws_normal), kRockStone, length(ws_vertex));
                        ws_normal = rock.n;
                        colormap.xyz = RockTone(mix(colormap.xyz, textureLod(tex0, vec2(0.5), 20.0).xyz, 0.65)) * rock.shade;
                    #endif
                    #if !defined(WATER)
                        colormap.xyz *= instance_color_tint.xyz;
                    #endif
                #endif

                #if !defined(PLANT)
                    #if defined(ALPHA)
                        float spec_amount = normalmap.a;
                    #else
                        float spec_amount = colormap.a;

                        #if !defined(CHARACTER) && !defined(ITEM) && !defined(METALNESS_PBR)
                            spec_amount = GammaCorrectFloat(spec_amount);
                        #endif
                    #endif
                #endif

                /*
                {
                vec3 world_dx = dFdx(world_vert);
                vec3 world_dy = dFdy(world_vert);
                ws_normal = normalize(cross(world_dx, world_dy));
                }*/

                #if defined(COLLISION)
                    {
                        vec3 world_dx = dFdx(world_vert);
                        vec3 world_dy = dFdy(world_vert);
                        vec3 ws_normal = normalize(cross(world_dx, world_dy));
                        vec3 custom_normal = texelFetch(light_decal_data_buffer, gl_PrimitiveID).xyz;
                        int val = int(custom_normal[1]);
                        ws_normal = mix(ws_normal, custom_normal, 0.8);
                        out_color.xyz = ws_normal.xyz * 0.5 + vec3(0.5);

                        if(val == 0 || custom_normal[1] == 1.0){
                        } else if(val <= 3){
                            out_color.xyz = vec3(0,1,0);

                            if(val == 2){
                                out_color.xyz += vec3(0.5,0.0,0.0);
                            }

                            if(val == 3){
                                out_color.xyz += vec3(0.0,0.0,0.5);
                            }
                        } else if(val <= 6){
                            out_color.xyz = vec3(1,0,0);

                            if(val == 5){
                                out_color.xyz += vec3(0.0,0.5,0.0);
                            }

                            if(val == 6){
                                out_color.xyz += vec3(0.0,0.0,0.5);
                            }
                        } else if(val==9){
                            out_color.xyz = vec3(0.5);
                        } else {
                            out_color.xyz = vec3(0,0,1);
                        }

                        //out_color.xyz *= color_tint;
                        float mult = 1.0;

                        if((int(world_vert.x)+int(world_vert.z))%2==0){
                            mult = 0.8;
                        }

                        if(int(world_vert.y)%2==0){
                            mult *= 0.8;
                        }

                        out_color.xyz *= mult;
                        out_color.a = 1.0;

                        return;
                    }
                #endif

                #if defined(CHARACTER)
                    spec_amount = GammaCorrectFloat(spec_amount);
                    float roughness = pow(1.0 - spec_amount, 20.0);
                #elif defined(ITEM)
                    float roughness = normalmap.a;
                #elif defined(METALNESS_PBR)
                    float roughness = (1.0 - normalmap.a);
                #elif defined(TERRAIN)
                    #if defined(SNOWY)
                        float old_spec = spec_amount;
                        float roughness = 0.99;
                        roughness = mix(roughness, 0.7, weight_map[1]);
                        roughness = mix(roughness, 0.2, weight_map[0]);
                        spec_amount = mix(spec_amount, 0.4, weight_map[1]);
                        spec_amount = mix(spec_amount, 0.5, weight_map[0]);
                        colormap.xyz *= mix(1.0, 0.25, weight_map[2]);
                        colormap.xyz *= mix(1.0, 0.5, weight_map[3]);
                        colormap.xyz *= mix(1.0, 0.8, weight_map[0]);
                    #elif defined(SNOW_EVERYWHERE2) || defined(SNOW_EVERYWHERE3)
                        float old_spec = spec_amount;
                        float roughness = 0.99;
                    #else
                        float roughness = 0.99;
                    #endif

                    /*
                    out_color.xyz = vec3(spec_amount);//colormap.a);
                    out_color.a = 1.0;

                    return;*/
                #elif defined(KEEP_SPEC)
                    float roughness = (1.0 - normalmap.a);
                #else
                    float roughness = mix(0.7, 1.0, pow((colormap.x + colormap.y + colormap.z) / 3.0, 0.01));
                #endif

                //out_color = vec4(vec3(roughness), 1.0);
                //return;

                //out_color = vec4(vec3(ws_normal), 1.0);
                //return;

                #if defined(PBR) && !defined(WATER) && !defined(WATERFALL)
                    float pbr_metal = pbr_material.y, pbr_reflect = pbr_material.z, pbr_ao = 1.0;
                    #if defined(DETAILMAP4)
                        // (each layer its own, as much as it shows)
                        roughness = 0.0;
                        pbr_reflect = 0.0;
                        pbr_metal = 0.0;
                        #if !defined(SCANNED_ROCK)
                        for (int i = 0; i < 4; ++i) {
                            if (weight_map[i] > 0.0) {
                                float layer_roughness = pbr_layer_roughness[i];
                                if (pbr_layer_maps[i] >= 0.0) {
                                    #if defined(TERRAIN)
                                        vec3 m = textureGrad(
                                            tex25,
                                            vec3(detail_coords * LAYER_TILES(i), pbr_layer_maps[i]),
                                            groundDx * LAYER_TILES(i), groundDy * LAYER_TILES(i)
                                        ).xyz;
                                    #else
                                        float s = GetInstancedDetailScale(instance_id)[i];
                                        vec3 m = textureGrad(tex25, vec3(base_tex_coords * s, pbr_layer_maps[i]), pomDx * s, pomDy * s).xyz;
                                    #endif
                                    pbr_ao -= weight_map[i] * (1.0 - m.x);
                                    layer_roughness = m.y;
                                    pbr_metal += weight_map[i] * m.z;
                                }
                                roughness += weight_map[i] * layer_roughness;
                                pbr_reflect += weight_map[i] * pbr_layer_reflectance[i];
                            }
                        }
                        #endif
                        #if !defined(TERRAIN)
                            #if !defined(SCANNED_ROCK)
                            if (pbr_material.w > 0.0) {
                                pbr_ao *= textureGrad(tex24, frag_tex_coords.xy, pomDx, pomDy).x;
                            }
                            #endif
                            #if defined(SCANNED_ROCK)
                                roughness = rock.rough;
                                pbr_reflect = 0.04;
                                pbr_metal = 0.0;
                                pbr_ao *= mix(rock.open, 1.0, pbr_cover);
                            #endif
                            roughness = mix(roughness, 0.92, pbr_cover);
                            pbr_reflect = mix(pbr_reflect, 0.022, pbr_cover);
                        #endif
                    #elif defined(CHARACTER)
                        // (its own maps' shine: fur dull, skin and metal as bright as they were painted)
                        roughness = mix(0.34, 0.92, roughness);
                        pbr_reflect = clamp(spec_amount * 0.12, 0.022, 0.08);
                        if (pbr_material.w > 0.0) {
                            vec3 m = texture(tex24, tex_coord).xyz;
                            pbr_ao = m.x;
                            roughness = m.y;
                            pbr_metal = m.z;
                            pbr_reflect = 0.04;
                        }
                    #else
                        #if defined(ITEM) || defined(METALNESS_PBR)
                            // (made so already: the normal map's alpha is their roughness, the colour map's their metalness)
                            pbr_metal = pow(clamp(spec_amount, 0.0, 1.0), 0.45);
                            pbr_reflect = 0.04;
                        #else
                            roughness = pbr_material.x;
                        #endif
                        #if defined(SCANNED_ROCK)
                            pbr_ao = rock.open;
                            roughness = rock.rough;
                        #else
                        if (pbr_material.w > 0.0) {
                            #ifdef POM_SINGLE
                                vec3 m = textureGrad(
                                    tex24, base_tex_coords, pomDx, pomDy
                                ).xyz;
                            #else
                                vec3 m = texture(tex24, frag_tex_coords).xyz;
                            #endif

                            pbr_ao = m.x;
                            roughness = m.y;
                            pbr_metal = m.z;
                        }
                        #endif
                    #endif
                    roughness = clamp(roughness, kPbrLeastRoughness, 1.0);
                    #if defined(FUR_SHELL)
                        pbr_ao *= FurOpen(fur_up, fur_told);
                        roughness = 0.85;
                        pbr_reflect = 0.015;
                    #endif
                #endif

                // wet character
                #if defined(CHARACTER)
                    float wet = 0.0;

                    if(blood_texel.g < 1.0){
                        wet = blood_texel.g;//pow(max(blood_texel.g-0.2, 0.0)/0.8, 0.5);

                        #if defined(RAINY) || defined(WET)
                            #if !defined(CHARACTER_DRY)
                                wet = 1.0;
                            #endif
                        #else
                            colormap.xyz *= mix(1.0, 0.5, wet);
                        #endif

                        roughness = mix(roughness, 0.3, wet);
                    }
                #endif

                #if defined(PLANT)
                    float spec_amount = 0.0;
                #endif

                float preserve_wetness = 1.0;
                float ambient_mult = 1.0;
                float env_ambient_mult = 1.0;

                vec3 flame_final_color = vec3(0.0, 0.0, 0.0);
                float flame_final_contrib = 0.0;

                #if defined(WATER)
                    float extra_froth = 0.0;
                #endif

                #if defined(CHARACTER)
                    float body_dull = 0.0;  // (wet or white: no light along the edges of dry fur)
                #endif
                #if defined(PBR) && !defined(WATER) && !defined(WATERFALL)
                    // Overgrowth Online: the snow on it (before the blood and the footprints, which lie on that)
                    float snow_white = 0.0, snow_hollow = 0.0;
                    #if defined(TERRAIN) && defined(DETAILMAP4) && !defined(SNOW_SHELL)
                        float sand_hollow = 0.0;
                        if (sand_map.w > 0.0 && weight_map.w > 0.03 && snow_now.y < 1.0) {
                            vec3 sand_land = textureLod(tex0, base_tex_coords, 0.0).xyz;
                            float sand_pale = smoothstep(0.16, 0.26, sand_land.r);
                            SandOnLand(world_vert, smoothstep(0.0, 0.7, weight_map.w), sand_pale, length(ws_vertex), sand_land, normalize(land_n), colormap.xyz, ws_normal, roughness, sand_hollow);
                        }
                    #endif
                    #if defined(TERRAIN) && defined(DETAILMAP4)
                        if (snow_now.w + dot(season_now, vec4(1.0)) > 0.0) {
                            // (as the grass on it: new, dry, dull, dead in winter)
                            float living = clamp((colormap.g / max(colormap.r, 0.001) - 0.95) * 6.0, 0.0, 1.0);
                            #if defined(FAR_MEADOW)
                                living *= 1.0 - meadow_share;  // (GrassTone has its season)
                            #endif
                            float drift = 0.6 * noise(world_vert.xz * 0.21) + 0.4 * noise(world_vert.xz * 1.3 + 17.0);
                            colormap.xyz *= mix(vec3(1.0), vec3(1.03, 1.07, 0.86), season_now.x * living);
                            colormap.xyz = mix(colormap.xyz, dot(colormap.xyz, vec3(0.3, 0.6, 0.1)) * vec3(1.40, 1.10, 0.52), living * clamp(season_now.y * (0.72 + 0.7 * drift), 0.0, 0.85));
                            colormap.xyz = mix(colormap.xyz, dot(colormap.xyz, vec3(0.3, 0.6, 0.1)) * vec3(1.22, 1.04, 0.50), living * season_now.z * clamp(0.40 + 0.5 * drift, 0.0, 0.8));
                            colormap.xyz = mix(colormap.xyz, dot(colormap.xyz, vec3(0.3, 0.6, 0.1)) * vec3(1.28, 1.02, 0.66), 0.88 * living * snow_now.w);
                        }
                    #endif
                    #if defined(CHARACTER)
                        snow_white = BodySnow(orig_vert, normalize(unrigged_normal), normalize(ws_normal), body_touch, length(ws_vertex));
                        #if defined(FUR_SHELL)
                            snow_white *= smoothstep(0.10, 0.55, fur_up + 0.35 * (snow_white - 0.5));  // (it lies on the ends of the hairs, the deeper the more there is)
                        #endif
                        ws_normal = normalize(mix(ws_normal, vec3(0.0, 1.0, 0.0), 0.25 * snow_white));
                        body_dull = snow_white;
                    #endif
                    #if defined(SNOW_SHELL) && defined(TERRAIN) && defined(DETAILMAP4)
                        // (under it is the ice, not the earth: WaterIce's colour, no bumps)
                        colormap.xyz = mix(colormap.xyz, vec3(0.19, 0.235, 0.26), snow_ice);
                        ws_normal = normalize(mix(ws_normal, vec3(0.0, 1.0, 0.0), snow_ice));
                        roughness = mix(roughness, 0.60, snow_ice);
                        pbr_ao = mix(pbr_ao, 1.0, snow_ice);
                    #endif
                    if (snow_now.y > 0.0) {
                        #if defined(TERRAIN) && defined(DETAILMAP4)
                            float snow_trodden;
                            snow_white = SnowOnLand(world_vert, land_n, 1.0 - pbr_ao, length(ws_vertex), ws_normal, snow_hollow, snow_trodden);
                            #if defined(SNOW_SHELL)
                                snow_white = mix(snow_white, IceSnowWhite(snow_over), snow_ice);
                            #endif
                            colormap.xyz = mix(colormap.xyz, SnowColor(world_vert, snow_trodden), snow_white);
                            roughness = mix(roughness, mix(0.80, 0.62, snow_trodden), snow_white);
                            pbr_reflect = mix(pbr_reflect, 0.022, snow_white);
                            pbr_metal *= 1.0 - snow_white;
                            pbr_ao = mix(pbr_ao, 1.0, snow_white);
                        #elif defined(PLANT)
                            snow_white = snow_now.y * smoothstep(0.05, 1.05, normalize(ws_normal).y + 0.75 * SnowPatches(world_vert * 2.6)) * SnowOpen(world_vert) * 0.80;
                        #elif !defined(ALPHA) && !defined(ITEM) && !defined(CHARACTER)
                            snow_white = SnowLies(world_vert, normalize(ws_normal).y, SnowPatches(world_vert)) * SnowOpen(world_vert);
                            ws_normal = normalize(mix(ws_normal, vec3(0.0, 1.0, 0.0), 0.35 * snow_white));
                        #endif
                    }
                #endif

                vec3 decal_diffuse_color = vec3(0.0);

                #if !defined(NO_DECALS)
                    #if defined(INSTANCED_MESH)
                        vec4 old_colormap = colormap;
                        float old_spec_amount = spec_amount;
                    #endif

                    #if defined(WATER)
                        roughness = 0.0;

                        #if defined(DIRECTED_WATER_DECALS)
                            colormap = vec4(0.0);
                        #endif
                    #endif

                    {
                        CalculateDecals(colormap, ws_normal, spec_amount, roughness, preserve_wetness, ambient_mult, env_ambient_mult, decal_diffuse_color, world_vert, time, decal_val, flame_final_color, flame_final_contrib);
                    }

                    #if defined(WATER)
                        #if defined(DIRECTED_WATER_DECALS)
                            extra_froth = colormap.r;
                            colormap.xyz = vec3(1.0);
                        #else
                            extra_froth = roughness;
                        #endif
                    #endif

                    #if defined(INSTANCED_MESH)
                        if(instance_color_tint[3] == -1.0){
                            colormap = old_colormap;
                            ambient_mult = 1.0;
                        }
                    #endif
                #endif

                #if (defined(SNOW_EVERYWHERE) || defined(SNOW_EVERYWHERE2) || defined(SNOW_EVERYWHERE3)) && !defined(WATER)
                    {
                        float snow_blend = 0.0;

                        #if !defined(CHARACTER) && !defined(ITEM)
                            #if defined(SNOW_EVERYWHERE)
                                float snow_low = -3;
                                float snow_high = 80;
                                float water = -3;
                                float snow_amount = pow(min(1.0, (world_vert.y - snow_low) / (snow_high - snow_low)), 0.2);
                                float snow_cover = ws_normal.y - mix(1.0, 0.2, snow_amount);

                                if(snow_cover > 0.0){
                                    snow_blend = min(1.0, snow_cover * 20.0);
                                }

                                if(world_vert.y < water){
                                    float wet = min(1.0, (water - world_vert.y)*0.7);
                                    spec_amount = mix(spec_amount, 0.1, wet);
                                    colormap.xyz = mix(colormap.xyz, vec3(0.0), wet*0.9);
                                    roughness = mix(roughness, 0.8, wet);
                                }
                            #else
                                #if defined(SNOW_EVERYWHERE2)
                                    float snow_cover = ws_normal.y - 0.2;
                                #elif defined(SNOW_EVERYWHERE3)
                                    float snow_cover = (ws_normal.y+max(0.0, abs(ws_normal.x)*0.65+0.25)) - 0.95;
                                #endif

                                #if defined(INSTANCED_MESH)
                                    if(instance_color_tint[3] == -1.0){
                                        snow_cover = 0.0;
                                    }
                                #endif

                                if(snow_cover > 0.0){
                                    snow_blend = min(1.0, snow_cover * 20.0);
                                }

                                #if defined(TERRAIN)
                                    snow_blend *= 1.0;
                                #endif

                                snow_blend *= roughness;
                            #endif
                        #else
                            snow_blend = (max(0.0, ws_normal.y - 0.3) * 1.0) * roughness;
                            snow_blend = mix(snow_blend, 0.0, blood_amount);
                        #endif

                        snow_blend *= preserve_wetness;

                        if(snow_blend > 0.0) {
                            colormap.xyz = mix(colormap.xyz, vec3(0.55), snow_blend);
                            roughness = mix(roughness, 0.6, snow_blend);
                            spec_amount = mix(spec_amount, 0.0, snow_blend);
                            ws_normal = mix(ws_normal, vec3(1.0), 0.3*snow_blend);
                            ws_normal = normalize(ws_normal);

                            #if !defined(TERRAIN) && !defined(ITEM) && !defined(CHARACTER)
                                instance_color_tint = mix(instance_color_tint, vec4(1.0), snow_blend);
                            #endif
                        }
                    }
                #endif

                #if defined(ALBEDO_ONLY)
                    out_color = vec4(colormap.xyz,1.0);

                    return;
                #endif

                vec3 shadow_tex = vec3(1.0);
                float rt_ao = 1.0;  // (Overgrowth Online RT: the ambient light left after occlusion)
                vec4 rt_gi_sh0 = vec4(0.0);  // (... and the light traced in its place: GI's SH)
                vec4 rt_gi_sh1 = vec4(0.0);
                bool rt_gi_here = false;

                #if defined(SIMPLE_SHADOW)
                    // (out of the branch below: derivatives in uniform control flow)
                    vec3 simple_shadow_X = dFdx(world_vert);
                    vec3 simple_shadow_Y = dFdy(world_vert);
                #endif
                #if defined(RT_LIGHTING)
                    // Overgrowth Online (RT): the traced shadow and AO where this is the surface
                    // the depth prepass saw (its depth within a thousandth), else the shadow map.
                    // A pixel on an edge (MSAA: the mask was traced from the depth's first
                    // sample, often the surface behind) takes the neighbour on its own surface
                    // (the closest depth within a hundredth): falling back there drew every
                    // silhouette in the shadow map's light and the probes' ambient, an outline
                    // of light round characters and ledges in the dark
                    ivec2 rt_texel = ivec2(gl_FragCoord.xy);
                    vec4 rt_lighting = texelFetch(tex21, rt_texel, 0);
                    bool rt_here = abs(rt_lighting.g - gl_FragCoord.z) <= 0.001 * rt_lighting.g;
                    #if defined(WATERFALL)
                        // (a waterfall's sheet isn't in the prepass, and its draw lights it as
                        // facing the sky: it borrowed the dark rock's behind it, shadow and GI, a
                        // grey waterfall. It keeps its own lighting, as its draw is made)
                        const bool rt_borrow = false;
                        rt_here = false;
                    #else
                        const bool rt_borrow = true;
                    #endif
                    // A character's fur (shells a few centimetres off its body, never in the
                    // prepass) matches nothing that close: a wider ring and a looser match then
                    // (a twentieth), still far short of the wall behind; without it the fur lit
                    // as the shadow map has it, a glowing outline in the dark. A character's
                    // own pixels then take the closest of all 25, however far: its fur's tufts
                    // stand off further still, and the surface RT saw beside them is its body
                    // or what it stands against, never the shadow map's sun
                    #if defined(FUR_SHELL)
                        // (the skin's, that the rays saw, for the fur over it: the mean of what lies about there, as wide as the fur is deep. Each hair
                        // with the closest one's, a shadow's edge was a grain of hairs in the light and hairs out of it)
                        float fur_sun = 0.0, fur_ao = 0.0, fur_seen = 0.0, fur_near = 1e30;
                        {
                            ivec2 rt_size = textureSize(tex21, 0);
                            float deep = 1.0 / gl_FragCoord.w, wide = clamp(0.0045 / max(length(fwidth(fur_root.xyz)) * 0.7, 0.00001), 1.0, 5.0);
                            for (int i = 0; i < 25; ++i) {
                                vec2 to = vec2(i % 5 - 2, i / 5 - 2);
                                ivec2 q = clamp(ivec2(gl_FragCoord.xy + to * wide), ivec2(0), rt_size - 1);
                                vec4 n = texelFetch(tex21, q, 0);
                                float under = n.g > 0.0 ? deep * (gl_FragCoord.z / n.g - 1.0) : 1e30;  // (metres behind this)
                                if (under < -0.03 || under > 0.09) {
                                    continue;
                                }
                                float much = exp(-0.30 * dot(to, to)), plants = mod(floor(n.b * (1.0 / 256.0)), 256.0) * (1.0 / 255.0);
                                fur_sun += much * (n.r < 0.0 ? n.r : min(n.r, max(n.r, floor(n.a * 0.5) * (1.0 / 255.0)) * plants));
                                fur_ao += much * mod(n.b, 256.0) * floor(n.b * (1.0 / 65536.0)) * (1.0 / 65025.0);
                                fur_seen += much;
                                if (dot(to, to) < fur_near) {
                                    fur_near = dot(to, to);
                                    rt_lighting = n;
                                    rt_texel = q;
                                    rt_here = true;
                                }
                            }
                        }
                    #endif
                    if (!rt_here && rt_borrow) {
                        ivec2 rt_size = textureSize(tex21, 0);
                        for (int ring = 1; ring <= 2 && !rt_here; ++ring) {
                            #if defined(CHARACTER)
                                float rt_best = ring == 1 ? 0.01 * gl_FragCoord.z : 1e30;
                                bool rt_whole = ring == 2;
                            #else
                                float rt_best = (ring == 1 ? 0.01 : 0.05) * gl_FragCoord.z;
                                bool rt_whole = false;
                            #endif
                            for (int dy = -ring; dy <= ring; ++dy) {
                                for (int dx = -ring; dx <= ring; ++dx) {
                                    if (max(abs(dx), abs(dy)) != ring && !rt_whole) {
                                        continue;  // (the ring's edge: the inside was looked at)
                                    }
                                    ivec2 q = clamp(ivec2(gl_FragCoord.xy) + ivec2(dx, dy), ivec2(0), rt_size - 1);
                                    vec4 n = texelFetch(tex21, q, 0);
                                    float diff = abs(n.g - gl_FragCoord.z);
                                    if (n.g > 0.0 && diff <= rt_best) {  // (not the sky's: nothing traced there)
                                        rt_best = diff;
                                        rt_lighting = n;
                                        rt_texel = q;
                                        rt_here = true;
                                    }
                                }
                            }
                        }
                    }
                    #if defined(RT_LIGHTING_DEBUG)
                        // (config rt_debug: red the sun's visibility, green the AO, blue the point
                        // lights' share where they're used, 0 where not)
                        out_color = vec4(max(rt_lighting.r, 0.0), mod(rt_lighting.b, 256.0) * (1.0 / 255.0), rt_here ? rt_lighting.a - 2.0 * floor(rt_lighting.a * 0.5) : 0.0, 1.0);
                        return;
                    #endif
                    // (rt_shadow.comp's PackLights and PackDim. The sun without the plants, times what those that cast no traced shadow
                    // leave of it; the ambient light's share of theirs goes with the AO)
                    float rt_plants = 1.0;
                    if (rt_here) {
                        rt_plants = mod(floor(rt_lighting.b * (1.0 / 256.0)), 256.0) * (1.0 / 255.0);
                        rt_lighting.r = rt_lighting.r < 0.0 ? rt_lighting.r : min(rt_lighting.r, max(rt_lighting.r, floor(rt_lighting.a * 0.5) * (1.0 / 255.0)) * rt_plants);
                        rt_lighting.a -= 2.0 * floor(rt_lighting.a * 0.5);
                        rt_ao = mod(rt_lighting.b, 256.0) * floor(rt_lighting.b * (1.0 / 65536.0)) * (1.0 / 65025.0);
                        rt_light_ratio = rt_lighting.a;
                        #if defined(FUR_SHELL)
                            if (fur_seen > 0.0) {
                                rt_lighting.r = fur_sun / fur_seen;
                                rt_ao = fur_ao / fur_seen;
                            }
                        #endif
                    }
                    #if defined(RT_GI)
                        // (the traced light in place of the ambient light. Its occlusion is in
                        // it, but denoised at GI's scale: the creases and contacts the AO rays
                        // see (rt_ao) still darken it, or RTAO did nothing with GI on)
                        if (rt_here) {
                            rt_gi_sh0 = texelFetch(tex22, rt_texel, 0);
                            rt_gi_sh1 = texelFetch(tex23, rt_texel, 0);
                            rt_gi_here = true;
                        }
                    #endif
                    if (rt_here && rt_lighting.r >= 0.0) {
                        shadow_tex.r = rt_lighting.r;
                    } else
                #endif
                {
                #if defined(SIMPLE_SHADOW)
                    {
                        vec3 norm = normalize(cross(simple_shadow_X, simple_shadow_Y));
                        float slope_dot = dot(norm, ws_light);
                        slope_dot = min(slope_dot, 1);
                        shadow_tex.r = GetCascadeShadow(tex4, shadow_coords, length(ws_vertex), slope_dot);
                    }
                #else
                    shadow_tex.r = GetCascadeShadow(tex4, shadow_coords, length(ws_vertex));
                #endif
                #if defined(RT_LIGHTING)
                    shadow_tex.r *= rt_plants;
                #endif
                }
                #if defined(SIMPLE_SHADOW)
                    shadow_tex.r *= ambient_mult;
                #endif

                shadow_tex.r *= CloudShadow(world_vert);

                #if defined(WATERFALL)
                    ws_normal = vec3(0,0.5,0);
                #endif

                CALC_DIRECT_DIFFUSE_COLOR

                diffuse_color += decal_diffuse_color;  // Is zero if decals aren't enabled

                bool use_amb_cube = false;
                bool use_3d_tex = false;
                vec3 ambient_cube_color[6];

                for(int i=0; i<6; ++i){
                    ambient_cube_color[i] = vec3(0.0);
                }

                vec3 ambient_color = vec3(0.0);

                #if defined(CAN_USE_3D_TEX)
                    for(int i=0; i<light_volume_num; ++i){
                        //vec3 temp = (world_vert - reflection_capture_pos[i]) / reflection_capture_scale[i];
                        vec3 temp = (light_volume_matrix_inverse[i] * vec4(world_vert, 1.0)).xyz;
                        vec3 scale_vec = (light_volume_matrix[i] * vec4(1.0, 1.0, 1.0, 0.0)).xyz;
                        float scale = dot(scale_vec, scale_vec);
                        float val = dot(temp, temp);

                        if(temp[0] <= 1.0 && temp[0] >= -1.0 &&
                                temp[1] <= 1.0 && temp[1] >= -1.0 &&
                                temp[2] <= 1.0 && temp[2] >= -1.0) {
                            vec3 tex_3d = temp * 0.5 + vec3(0.5);
                            vec4 test = texture(tex16, vec3((tex_3d[0] + 0)/ 6.0, tex_3d[1], tex_3d[2]));

                            if(test.a >= 1.0 && tex_3d[0] > 0.01 && tex_3d[0] < 0.99){
                                for(int j=1; j<6; ++j){
                                    ambient_cube_color[j] = texture(tex16, vec3((tex_3d[0] + j)/ 6.0, tex_3d[1], tex_3d[2])).xyz;
                                }

                                ambient_cube_color[0] = test.xyz;
                                ambient_color = SampleAmbientCube(ambient_cube_color, ws_normal);
                                use_3d_tex = true;
                            }
                        }
                    }
                #endif

                if(!use_3d_tex){
                    use_amb_cube = false;

                    #if defined(CAN_USE_LIGHT_PROBES)
                        uint guess = 0u;
                        int grid_coord[3];
                        bool in_grid = true;

                        for(int i=0; i<3; ++i){
                            if(world_vert[i] > grid_bounds_max[i] || world_vert[i] < grid_bounds_min[i]){
                                in_grid = false;
                                break;
                            }
                        }

                        if(in_grid){
                            grid_coord[0] = int((world_vert[0] - grid_bounds_min[0]) / (grid_bounds_max[0] - grid_bounds_min[0]) * float(subdivisions_x));
                            grid_coord[1] = int((world_vert[1] - grid_bounds_min[1]) / (grid_bounds_max[1] - grid_bounds_min[1]) * float(subdivisions_y));
                            grid_coord[2] = int((world_vert[2] - grid_bounds_min[2]) / (grid_bounds_max[2] - grid_bounds_min[2]) * float(subdivisions_z));
                            int cell_id = ((grid_coord[0] * subdivisions_y) + grid_coord[1])*subdivisions_z + grid_coord[2];
                            uvec4 data = texelFetch(ambient_grid_data, cell_id/4);
                            guess = data[cell_id%4];
                            use_amb_cube = GetAmbientCube(world_vert, num_tetrahedra, ambient_color_buffer, ambient_cube_color, guess);
                        }

                        ambient_color = SampleAmbientCube(ambient_cube_color, ws_normal);
                    #endif

                    if(!use_amb_cube){
                        ambient_color = LookupCubemapSimpleLod(ws_normal, spec_cubemap, 5.0);
                    }
                }

                #if defined(VOLCANO)
                    {
                        float height = world_vert.y + 22;

                        vec3 center = vec3(-33, -32, 2.5);
                        vec3 offset = world_vert - center;
                        offset.y = 0.0;
                        float direct_light = max(0.0, dot(normalize(center - world_vert), ws_normal));
                        direct_light = mix(direct_light, 1.0, min(1.0, 1.0/pow(height, 0.7)));
                        //ambient_color = vec3(direct_light);

                        #if defined(LESS_GLOW)
                            ambient_color += direct_light * vec3(1,0.1,0) / max(1.0, pow(height, 1.8)) * 10.0;
                        #else
                            ambient_color += direct_light * vec3(1,0.1,0) / max(1.0, pow(height, 1.0)) * 10.0;
                        #endif
                    }
                #endif

                #if defined(TERRAIN_DEPTH_GRASS_TEST)
                    #if defined(TERRAIN)
                        float val = 0.0;
                        vec3 sample_point = world_vert;

                        for(int i=0; i<10; ++i){
                            float height = sample_point.y - world_vert.y;
                            val += (noise(sample_point.xz*40)+1.0)*0.005*height*10.0;
                            sample_point -= normalize(ws_vertex) * 0.02;
                        }

                        out_color.xyz = vec3(val);
                        out_color.a = 1.0;
                        gl_FragDepth = UnLinearizeDepth(LinearizeDepth(gl_FragCoord.z)-(noise(gl_FragCoord.xy*vec2(0.4,0.03))+2.0)*0.05/abs(normalize(ws_vertex).y));

                        //return;
                    #endif
                #endif

                // Screen space reflection test
                #if !defined(SIMPLE_WATER)
                    #define SCREEN_SPACE_REFLECTION
                #endif

                #if defined(SCREEN_SPACE_REFLECTION) && !defined(DEPTH_ONLY)
                    #if defined(WATER)
                        vec3 screen_space_reflect;

                        #if defined(RT_REFLECTIONS)
                        {
                            // Overgrowth Online (RT): the water's reflection traced (the captures where nothing's met)
                            vec3 spec_map_vec = normalize(reflect(ws_vertex,ws_normal));
                            #if defined(LIVE_WATER)
                                if (ws_vertex.y < 0.0) {
                                    spec_map_vec = WaterAway(spec_map_vec, water_here.rough);
                                }
                            #endif
                            vec3 water_normal = gl_FrontFacing ? ws_normal : -ws_normal;
                            #if defined(NO_REFLECTION_CAPTURE)
                                vec3 captured = vec3(0.0);
                            #else
                                vec3 captured = LookUpReflectionShapes(ref_cap_cubemap, world_vert, spec_map_vec, 0.0) * ambient_mult * env_ambient_mult;
                            #endif
                            #if defined(LIVE_WATER)
                                // (mixed over by chance, a pixel and a frame, from 10 to 5 hundredths of it seen)
                                float live_seen = WaterSheen(clamp(-dot(normalize(ws_vertex), ws_normal), 0.0, 1.0), water_here.rough);
                                rt_lean = water_lake.w <= 0.0 && live_seen < 0.05 + 0.05 * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))) + time * 7.3) ? 1.0 : 0.0;
                            #endif
                            #if defined(LIVE_WATER)
                                // (every second pixel, the others the next frame: these take their neighbour's, one of the same four)
                                bool live_left = (int(gl_FragCoord.x) & 1) == 0, live_mine = ((int(gl_FragCoord.x) + int(gl_FragCoord.y) + int(RtHash(uint(time * 977.0)) & 1u)) & 1) == 0;
                                screen_space_reflect = live_mine ? RtReflect(world_vert, water_normal, spec_map_vec, 0.0, captured) : vec3(0.0);
                                vec3 live_beside = dFdxFine(screen_space_reflect);
                                screen_space_reflect = live_mine ? screen_space_reflect : max(vec3(0.0), live_left ? live_beside : -live_beside);
                            #else
                            screen_space_reflect = RtReflect(world_vert, water_normal, spec_map_vec, 0.0, captured);
                            #endif
                            rt_lean = 0.0;
                            out_color.xyz = screen_space_reflect;
                        }
                        #else
                        {
                            vec3 spec_map_vec = normalize(reflect(ws_vertex,ws_normal));
                            #if defined(LIVE_WATER)
                                if (ws_vertex.y < 0.0) {
                                    spec_map_vec = WaterAway(spec_map_vec, water_here.rough);
                                }
                            #endif
                            //out_color.xyz = vec3(0.0);
                            #if defined(LIVE_WATER)
                                float live_sure;
                                screen_space_reflect = ScreenMirror(world_vert, spec_map_vec, projection_view_mat, tex17, tex18, live_sure);
                                #if !defined(NO_REFLECTION_CAPTURE)
                                    screen_space_reflect = mix(LookUpReflectionShapes(ref_cap_cubemap, world_vert, spec_map_vec, 0.0) * ambient_mult * env_ambient_mult, screen_space_reflect, live_sure);
                                #endif
                                out_color.xyz = screen_space_reflect;
                            #else
                            bool done = false;
                            bool good = false;
                            int count = 0;
                            vec4 proj_test_point;
                            float step_size = 0.01;
                            vec3 march = world_vert;
                            float screen_step_mult = abs(dot(spec_map_vec, normalize(ws_vertex)));
                            float random = rand(gl_FragCoord.xy);

                            vec3 test_point = march;
                            proj_test_point = (projection_view_mat * vec4(test_point, 1.0));
                            proj_test_point /= proj_test_point.w;
                            proj_test_point.xy += vec2(1.0);
                            proj_test_point.xy *= 0.5;
                            vec2 a = proj_test_point.xy;

                            test_point += spec_map_vec * 0.1;
                            proj_test_point = (projection_view_mat * vec4(test_point, 1.0));
                            proj_test_point /= proj_test_point.w;
                            proj_test_point.xy += vec2(1.0);
                            proj_test_point.xy *= 0.5;
                            vec2 b = proj_test_point.xy;

                            screen_step_mult = length(a - b) * 10.0;
                            step_size /= screen_step_mult;
                            float buf_extend = 0.05;

                            while(!done){
                                march += spec_map_vec * step_size;
                                test_point = march + (spec_map_vec * step_size * random * 1.5);
                                proj_test_point = (projection_view_mat * vec4(test_point, 1.0));
                                proj_test_point /= proj_test_point.w;
                                proj_test_point.xy += vec2(1.0);
                                proj_test_point.xy *= 0.5;
                                proj_test_point.z = LinearizeDepth(proj_test_point.z);  // (z is [0, 1] already: reversed-Z)
                                float depth = LinearizeDepth(textureLod(tex18, proj_test_point.xy, 0.0).r);
                                ++count;

                                if(count > 20 || proj_test_point.x < -buf_extend || proj_test_point.y < 0.0 || proj_test_point.x > 1.0+buf_extend || proj_test_point.y > 1.0){
                                    done = true;
                                }

                                if((count > 20 && depth > proj_test_point.z) || (depth < proj_test_point.z && abs(depth - proj_test_point.z) < step_size * 2.0)){
                                    done = true;
                                    good = true;
                                    march -= spec_map_vec * step_size;
                                }

                                if(!done){
                                    step_size *= 1.5;
                                }
                            }

                            if(good){
                                done = false;
                                count = 0;

                                while(!done){
                                    march += spec_map_vec * step_size * 0.2;
                                    test_point = march + (spec_map_vec * step_size * random * 1.5 * 0.2);
                                    proj_test_point = (projection_view_mat * vec4(test_point, 1.0));
                                    proj_test_point /= proj_test_point.w;
                                    proj_test_point.xy += vec2(1.0);
                                    proj_test_point.xy *= 0.5;
                                    proj_test_point.z = LinearizeDepth(proj_test_point.z);  // (z is [0, 1] already: reversed-Z)
                                    float depth = LinearizeDepth(textureLod(tex18, proj_test_point.xy, 0.0).r);
                                    ++count;

                                    if(count > 10 || proj_test_point.x < -buf_extend || proj_test_point.y < 0.0 || proj_test_point.x > 1.0+buf_extend || proj_test_point.y > 1.0){
                                        done = true;
                                    }

                                    if((count > 10 && depth > proj_test_point.z) || (depth < proj_test_point.z && abs(depth - proj_test_point.z) < step_size * 2.0)){
                                        done = true;
                                    }
                                }
                            }

                            //out_color.r = depth * 0.01;
                            //out_color.g = proj_test_point.z * 0.01;
                            //out_color.b = 0.0;
                            //out_color.xyz = texture(tex17, proj_test_point.xy).xyz;
                            //out_color.xyz = vec3(proj_test_point.x);
                            float reflect_amount = min(1.0, pow(-abs(dot(ws_normal, normalize(ws_vertex))) + 1.0, 2.0));
                            reflect_amount = 1.0;
                            float screen_space_amount = 0.0;
                            //good = false;
                            vec3 reflect_color = vec3(0.0);

                            if(good){
                                /*proj_test_point = (prev_projection_view_mat * vec4(test_point, 1.0));
                                proj_test_point /= proj_test_point.w;
                                proj_test_point.xy += vec2(1.0);
                                proj_test_point.xy *= 0.5;
                                proj_test_point.z = (proj_test_point.z + 1.0) * 0.5;
                                proj_test_point.z = LinearizeDepth(proj_test_point.z);*/

                                reflect_color = textureLod(tex17, proj_test_point.xy, 0.0).xyz;
                                screen_space_amount = 1.0;
                                //screen_space_amount *= min(1.0, max(0.0, pow((0.5 - abs(proj_test_point.x-0.5))*2.0, 1.0))*8.0);
                                screen_space_amount *= min(1.0, max(0.0, pow((0.5 - abs(proj_test_point.y-0.5))*2.0, 1.0))*8.0);
                            }

                            #if !defined(NO_REFLECTION_CAPTURE)
                                reflect_color = mix(reflect_color,
                                    LookUpReflectionShapes(ref_cap_cubemap, world_vert, spec_map_vec, 0.0/*roughness * 3.0*/) * ambient_mult * env_ambient_mult,
                                    1.0 - screen_space_amount);
                            #endif

                            screen_space_reflect = reflect_color;
                            out_color.xyz = mix(out_color.xyz, reflect_color, reflect_amount);
                            //out_color.xyz = vec3(reflect_amount);
                            //out_color.xyz = vec3(abs(depth - proj_test_point.z) * 0.1);
                            #endif  // LIVE_WATER
                        }
                        #endif  // RT_REFLECTIONS
                    #endif  // WATER
                #endif  // defined(SCREEN_SPACE_REFLECTION) && !defined(DEPTH_ONLY)

                #if defined(SSAO_TEST)
                    env_ambient_mult *= SSAO(ws_vertex);
                #endif

                // (the ambient light's dimming by the level's shadow decals: the rasterized
                // ambient's own way of keeping caves dark)
                #if defined(PBR) && !defined(WATER) && !defined(WATERFALL)
                    rt_ao *= clamp(pbr_ao, 0.0, 1.0);
                #endif
                float ambient_dim = ambient_mult * env_ambient_mult;
                #if defined(RT_GI)
                    if (rt_gi_here) {
                        // (Overgrowth Online RT: GI's two traced bounces and skylight in place of
                        // the game's rasterized ambient (its sky cube map wherever a surface is),
                        // as traced: their occlusion is in them, so the shadow decals don't dim
                        // them again)
                        ambient_color = RtGiResolve(rt_gi_sh0, rt_gi_sh1, normalize(ws_normal));
                        ambient_dim = 1.0;
                    }
                #endif
                #if defined(NATURAL)
                    ambient_dim *= NATURAL_SHADE;
                #endif
                diffuse_color += ambient_color * GetAmbientContrib(shadow_tex.g) * ambient_dim * rt_ao;
                #if defined(NATURAL)
                    // (straight from the sky: without it the deep woods were black)
                    diffuse_color += textureLod(spec_cubemap, vec3(0.0, 1.0, 0.0), 5.0).xyz * (NATURAL_SKYLIGHT * rt_ao);
                    if (weather_flash.w > 0.0) {
                        diffuse_color += NaturalFlash(normalize(ws_normal), ambient_color, spec_cubemap) * rt_ao;
                    }
                #endif
                #if defined(RT_AMBIENT_DEBUG)
                    // (config rt_debug 2: the ambient light alone, GI's or the probes' and the sky's)
                    out_color = vec4(ambient_color * GetAmbientContrib(shadow_tex.g) * ambient_dim * rt_ao, 1.0);
                    return;
                #endif

                #if defined(BEACH)
                    float kBeachLevel = 16.7 + sin(time*0.5-2.0)*0.05;
                #endif

                #if defined(WATERFALL_ARENA)
                    float kBeachLevel = 95;
                #endif

                #if defined(PBR) && !defined(WATER) && !defined(WATERFALL)
                    // Overgrowth Online: one light for every material (pbr.glsl)
                    ws_normal = normalize(ws_normal);
                    vec3 pbr_view = normalize(-ws_vertex);
                    vec3 pbr_normal = ws_normal;
                    #if defined(PLANT) || defined(ALPHA)
                        pbr_normal *= dot(pbr_normal, pbr_view) < 0.0 ? -1.0 : 1.0;  // (a card: the side one sees)
                    #endif
                    #if (defined(RAINY) || defined(WET)) && !defined(CHARACTER)
                        roughness *= mix(0.3, 1.0, 1.0 - preserve_wetness);
                    #endif
                    #if defined(PLANT)
                        #if defined(CARD)
                            vec3 card_bark = colormap.xyz, translucent_map = colormap.xyz * card_through.xyz;
                        #else
                        vec3 translucent_map = texture(translucency_tex, frag_tex_coords).xyz;
                        #endif
                        #if defined(NATURAL)
                            // (several bushes and weeds come with an all but black picture of it: a thin leaf lets light through all the same)
                            translucent_map = max(translucent_map, colormap.xyz * 0.42);
                            colormap.xyz = LeafGreen(colormap.xyz * vec3(0.56, 0.66, 0.38));
                            translucent_map = LeafThrough(translucent_map * vec3(0.62, 0.78, 0.30)) * LeafLets(dot(pbr_normal, ws_light), dot(-pbr_view, ws_light));
                        #endif
                        #if defined(NATURAL)
                            colormap.xyz *= LeafTint(instance_color_tint.xyz);
                            translucent_map *= min(LeafTint(instance_color_tint.xyz), vec3(1.15));
                        #else
                            colormap.xyz *= instance_color_tint.xyz;
                            translucent_map *= instance_color_tint.xyz;
                        #endif
                        #if defined(NATURAL)
                        {
                            // (one bough yellower, the next darker: a crown was one flat green)
                            float bough = 0.65 * noise(world_vert.xz * 0.45 + world_vert.y * 0.37) + 0.35 * noise(world_vert.xz * 1.9 - world_vert.y * 1.3);
                            vec3 turn = vec3(1.0 + 0.30 * bough, 1.0 + 0.22 * bough, 1.0 + 0.06 * bough);
                            colormap.xyz *= turn;
                            translucent_map *= turn;
                        }
                        #endif
                        #if !defined(DETAIL_OBJECT)
                            // (after the trees' own tints: brown leaves, which let brown light through; bare twigs are grey wood, and let none)
                            if (dot(winter_leaf, vec4(1.0)) > 0.0) {
                                colormap.xyz = mix(colormap.xyz, dot(colormap.xyz, vec3(0.3, 0.6, 0.1)) * leaf_turned.rgb, leaf_turned.a);
                                translucent_map = winter_leaf.x > 1.5 ? vec3(0.0) : mix(translucent_map, dot(translucent_map, vec3(0.3, 0.6, 0.1)) * leaf_turned.rgb, leaf_turned.a);
                                colormap.xyz *= mix(vec3(1.0), vec3(1.12, 1.10, 0.80), leaf_new) * mix(vec3(1.0), vec3(1.16, 0.95, 0.72), season_now.y * leaf_old);
                                translucent_map *= mix(vec3(1.0), vec3(1.22, 1.16, 0.86), leaf_new);
                            }
                        #endif
                        #if defined(CARD)
                            colormap.xyz = mix(colormap.xyz, card_bark, card.wood);
                            translucent_map *= 1.0 - card.wood;
                        #endif
                    #elif defined(METALNESS_PBR)
                        colormap.xyz *= instance_color_tint.xyz;
                    #elif !defined(ALPHA) && !defined(DETAILMAP4) && !defined(CHARACTER) && !defined(ITEM)
                        colormap.xyz *= mix(vec3(1.0), instance_color_tint.xyz, normalmap.a);
                        #if defined(NATURAL) && !defined(TERRAIN) && !defined(SKY)
                        {
                            // Overgrowth Online: loose stones, trunks and logs have lain or stood here for years: moss on what
                            // looks up and on the side away from the sun, in patches by the place, so no two alike
                            float lum = dot(colormap.xyz, vec3(0.3, 0.6, 0.1));
                            colormap.b = min(colormap.b, colormap.g * 1.02);
                            float patches = 0.6 * noise(world_vert.xz * 1.6 + world_vert.y * 1.1) + 0.4 * noise(world_vert.xz * 5.3 - world_vert.y * 4.1);
                            float shade = -dot(ws_normal.xz, normalize(ws_light.xz + vec2(0.0001)));
                            float moss = smoothstep(0.25, 0.95, 0.75 * ws_normal.y + 0.30 * shade + 0.75 * patches) * 0.62;
                            // (the stock mossy logs are green all round already: no more on top, and theirs less bright)
                            float green = smoothstep(0.12, 0.45, (colormap.g - max(colormap.r, colormap.b)) / max(colormap.g, 0.001));
                            mossy = max(moss, green);
                            moss *= 1.0 - green;
                            colormap.xyz *= mix(vec3(1.0), vec3(0.88, 0.68, 0.72), green);
                            colormap.xyz = mix(colormap.xyz, vec3(0.040, 0.054, 0.014) * clamp(lum / 0.12, 0.45, 1.7), moss);
                        }
                        #endif
                    #endif
                    #if defined(ITEM)
                        colormap.xyz = mix(colormap.xyz, blood_tint * 0.4, blood_amount);
                        pbr_metal *= 1.0 - blood_amount;
                        roughness = mix(roughness, 0.25, blood_amount * 0.6);
                    #endif
                    #if defined(DAMP_FOG) || defined(RAINY) || defined(MISTY) || defined(VOLCANO) || defined(WATERFALL_ARENA) || defined(SKY_ARK) || defined(SHADOW_POINT_LIGHTS)
                        ambient_mult *= env_ambient_mult;
                    #endif
                    pbr_metal = clamp(pbr_metal, 0.0, 1.0);
                    #if defined(CHARACTER)
                        float grime = 0.0;
                        if (body_sand.w + body_mud.w > 0.0) {
                            grime = GrimeBody(colormap.xyz, roughness, pbr_reflect, pbr_metal, orig_vert, normalize(unrigged_normal), body_sanded, body_muddied, length(ws_vertex));
                            body_dull = max(body_dull, 0.8 * grime);
                        }
                    #endif
                    if (snow_white > 0.0) {
                        #if !defined(TERRAIN)
                            #if defined(CHARACTER)
                                colormap.xyz = mix(colormap.xyz, kSnow * BodySnowShade(orig_vert, normalize(unrigged_normal), length(ws_vertex)), snow_white);
                            #else
                                colormap.xyz = mix(colormap.xyz, SnowColor(world_vert, 0.0), snow_white);
                            #endif
                            roughness = mix(roughness, 0.80, snow_white);
                            pbr_reflect = mix(pbr_reflect, 0.022, snow_white);
                            pbr_metal *= 1.0 - snow_white;
                        #endif
                        #if defined(PLANT)
                            translucent_map *= 1.0 - 0.8 * snow_white;
                            // (white ground lights it from below)
                            diffuse_color += GetDirectColor(mix(0.5, 1.0, shadow_tex.r)) * (primary_light_color.a * 0.16 * snow_now.y);
                        #endif
                        #if !defined(PLANT)
                        {
                            // (into it and out again a little farther on: softer shades, the blue goes farthest)
                            vec3 sun_in = GetDirectColor(shadow_tex.r) * primary_light_color.a;
                            diffuse_color += sun_in * SunSpread(dot(ws_normal, ws_light), kSnowSpread) * snow_white;
                            diffuse_color += sun_in * (SnowOnward(dot(-pbr_view, ws_light), clamp(dot(ws_normal, pbr_view), 0.0, 1.0)) * snow_white);
                        }
                        #endif
                        diffuse_color *= SnowHollow(snow_hollow);
                    }
                    #if defined(NATURAL) && !defined(PLANT)
                        if (mossy > 0.0) {
                            diffuse_color += GetDirectColor(shadow_tex.r) * primary_light_color.a * SunSpread(dot(ws_normal, ws_light), kMossSpread) * (mossy * (1.0 - snow_white));
                        }
                    #endif
                    #if defined(FAR_MEADOW)
                        if (meadow_share > 0.01) {
                            // (lit as its tufts are, above: from both sides alike, the sun through the blades)
                            vec3 meadow_sun = GetDirectColor(shadow_tex.r) * primary_light_color.a;
                            float against = pow(max(0.0, dot(-pbr_view, ws_light)), 4.0);
                            vec3 through = mix(diffuse_color, diffuse_color * 0.45 + meadow_sun * 0.30, 0.75) + meadow_sun * vec3(0.48, 0.52, 0.13) * (0.10 + 1.3 * against);
                            diffuse_color = mix(diffuse_color, through * meadow_lit, meadow_share * (1.0 - snow_white));
                        }
                    #endif
                    #if defined(TERRAIN) && defined(DETAILMAP4) && !defined(SNOW_SHELL)
                        diffuse_color *= 1.0 - sand_hollow * (1.0 - snow_white);
                        #if defined(ROUGH_GROUND)
                            diffuse_color *= 1.0 - 0.45 * rough_hollow * (1.0 - snow_white);
                        #endif
                    #endif
                    #if defined(CHARACTER)
                    {
                        vec3 body_n = normalize(unrigged_normal);
                        float body_wet = BodyWet(orig_vert, body_n, body_wash) * (1.0 - snow_white) * (1.0 - 0.65 * grime);
                        if (body_wet > 0.0) {
                            vec3 round = cross(vec3(0.0, 1.0, 0.0), body_n);
                            round = normalize(round + vec3(0.0001, 0.0, 0.0));
                            WetBody(colormap.xyz, roughness, pbr_reflect, pbr_normal, orig_vert, body_n,
                                    normalize(concat_bone1 * round.x + concat_bone2 * round.y + concat_bone3 * round.z), body_wet, 1.0 - 0.9 * pbr_metal, length(ws_vertex), time);
                            body_dull = max(body_dull, 0.8 * body_wet);
                        }
                    }
                    #elif !defined(ALPHA) && !defined(SKY) && !defined(EMISSIVE)
                    #if defined(NATURAL) && !defined(PLANT) && !defined(ITEM)
                        WaterWets(colormap.xyz, roughness, world_vert, 1.0 - pbr_metal);
                    #endif
                    #if defined(PUDDLE_MIRROR)
                        float puddle_here = 0.0;
                    #endif
                    if (weather_ground.x > 0.0) {
                        #if defined(PLANT)
                            colormap.xyz *= 1.0 - 0.16 * weather_ground.x;
                        #else
                            float rain_puddle = 0.0;
                            float water_covers = WaterCovers(world_vert);
                            vec3 unrained = colormap.xyz, unrained_normal = pbr_normal;
                            float unrained_rough = roughness;
                            #if defined(TERRAIN) && defined(DETAILMAP4)
                                rain_puddle = Puddle(world_vert, land_up, 1.0 - pbr_ao + rough_low, weight_map) * (1.0 - snow_white) * (1.0 - water_covers);
                                #if defined(SNOW_SHELL)
                                    rain_puddle *= 1.0 - snow_ice;
                                #endif
                                #if defined(PUDDLE_MIRROR)
                                    puddle_here = rain_puddle;
                                #endif
                            #endif
                            #if defined(ITEM)
                                const float kSoaks = 0.30;
                            #else
                                const float kSoaks = 1.0;
                            #endif
                            RainOn(colormap.xyz, roughness, pbr_reflect, pbr_metal, pbr_normal, world_vert, kSoaks * (1.0 - pbr_metal) * (1.0 - 0.9 * snow_white), rain_puddle, length(ws_vertex));
                            colormap.xyz = mix(colormap.xyz, unrained, water_covers);
                            pbr_normal = normalize(mix(pbr_normal, unrained_normal, water_covers));
                            // (wet snow is grains still, no mirror: with the rain that ended a winter all of it traced reflections, 7 ms at 1440p)
                            roughness = mix(roughness, unrained_rough, max(water_covers, 0.9 * snow_white));
                        #endif
                    }
                    #endif
                    pbr_f0 = mix(vec3(pbr_reflect), colormap.xyz, pbr_metal);
                    #if defined(PLANT)
                        // (a leaf's wax shines in small spots, not over a whole card: a card is many leaves every which way)
                        roughness = max(roughness, mix(0.68, 0.46, weather_ground.x));  // (wet, they shine)
                        pbr_alpha2 = pow(roughness, 4.0);  // (no bumps to follow across its cards' edges)
                    #else
                        pbr_alpha2 = PbrAlpha2(pbr_normal, roughness);
                    #endif
                    roughness = pow(pbr_alpha2, 0.25);
                    pbr_edge = PbrEdge(pbr_f0, roughness);
                    #if defined(PLANT) || defined(ALPHA)
                        pbr_edge = min(pbr_edge, 0.08);  // (a card seen edge-on is not a leaf seen edge-on: no white sheen)
                    #elif defined(TERRAIN)
                        pbr_edge = max(pbr_f0.g, pbr_edge * pbr_edge);  // (dry ground seen far off: no sky sheen; wet ground, smooth, keeps it)
                    #endif

                    // the lamps, then the sun
                    vec3 spec_color = vec3(0.0);
                    CalculateLightContrib(diffuse_color, spec_color, ws_vertex, world_vert, pbr_normal, roughness, light_val, ambient_mult);
                    vec3 pbr_sun = GetDirectColor(shadow_tex.r) * primary_light_color.a * pomSunVisibility;
                    vec3 pbr_shine = PbrSpecular(pbr_normal, pbr_view, ws_light);
                    #if defined(PLANT)
                        pbr_shine *= 0.40;  // (leaves stand in front of each other, and every which way: no card shows that)
                    #endif
                    #if defined(NATURAL)
                        pbr_shine *= 0.42;  // (the sun there is 2.4 times itself, GetDirectColor: its light, not its glare on bark and stone)
                    #endif
                    spec_color += pbr_sun * pbr_shine;

                    // the surroundings: the sky and the captures, shut out where things stand in the way
                    float pbr_nv = clamp(dot(pbr_normal, pbr_view), 0.0, 1.0);
                    vec3 spec_map_vec = reflect(-pbr_view, pbr_normal);
                    #if defined(PLANT)
                        vec3 pbr_around = ambient_color;  // (a wood is leaf over leaf: the light already looked up)
                    #elif defined(NATURAL) || defined(NO_REFLECTION_CAPTURE)
                        vec3 pbr_around = textureLod(spec_cubemap, spec_map_vec, roughness * 5.0).xyz;
                    #else
                        vec3 pbr_around = LookUpReflectionShapes(ref_cap_cubemap, world_vert, spec_map_vec, min(2.5, roughness * 5.0));
                    #endif
                    float pbr_dim = ambient_mult * env_ambient_mult;
                    #if defined(RT_GI)
                        if (rt_gi_here) {
                            // (the traced light from there: alone for what is rough, to dim the sky's sharp picture for what is smooth)
                            vec3 traced = RtGiResolve(rt_gi_sh0, rt_gi_sh1, spec_map_vec) * GetAmbientContrib(shadow_tex.g);
                            #if !defined(PLANT)
                            if (roughness < 0.70) {
                                const vec3 kLuma = vec3(0.2126, 0.7152, 0.0722);
                                float open = clamp(dot(traced, kLuma) / max(dot(textureLod(spec_cubemap, spec_map_vec, 5.0).xyz, kLuma), 0.0001), 0.0, 1.0);
                                traced = mix(pbr_around * open, traced, smoothstep(0.30, 0.70, roughness));
                            }
                            #endif
                            pbr_around = traced;
                            pbr_dim = 1.0;
                        }
                    #endif
                    pbr_around *= pbr_dim * PbrSpecularOcclusion(pbr_nv, rt_ao, roughness);
                    #if defined(MIRROR_WRITES) && !defined(PLANT) && !defined(SAND_SHELL)
                        // (traced later, from what is left here: its part of the surroundings is left out; a ray that meets nothing gets the sky, as shut out as here)
                        float mirrored = RtReflectWeight(roughness);
                        if (mirrored > 0.0) {
                            const vec3 kLumaHere = vec3(0.2126, 0.7152, 0.0722);
                            out_mirror_normal = vec4(pbr_normal, roughness);
                            out_mirror_share.a = sqrt(clamp(dot(pbr_around, kLumaHere) / max(dot(textureLod(spec_cubemap, spec_map_vec, roughness * 5.0).xyz, kLumaHere), 0.00001), 0.0, 1.0));
                            pbr_around *= 1.0 - mirrored;
                        }
                    #elif defined(RT_REFLECTIONS) && !defined(PLANT)
                        pbr_around = RtReflection(over_ground, pbr_normal, spec_map_vec, roughness, pbr_around);
                    #endif
                    #if defined(PUDDLE_MIRROR)
                        if (last_frame.x > 0.0 && puddle_here > 0.35) {
                            float mirror_sure;
                            vec3 mirrored = ScreenMirror(world_vert, normalize(vec3(spec_map_vec.x, max(spec_map_vec.y, 0.02), spec_map_vec.z)), last_seen, tex42, tex43, mirror_sure);
                            // (the sun's own disc is in the picture too, and its shine added already)
                            pbr_around = mix(pbr_around, min(mirrored, vec3(8.0)), mirror_sure * smoothstep(0.35, 0.95, puddle_here));
                        }
                    #endif
                    vec3 pbr_back = PbrSurroundings(pbr_f0, roughness, pbr_nv);
                    spec_color += pbr_around * pbr_back;
                    #if defined(MIRROR_WRITES) && !defined(PLANT) && !defined(SAND_SHELL)
                        out_mirror_share.rgb = sqrt(clamp(pbr_back * mirrored, vec3(0.0), vec3(1.0)));
                    #endif

                    // what isn't reflected goes in, and comes out in the surface's colour; nothing does out of metal
                    vec3 color = diffuse_color * colormap.xyz * (1.0 - pbr_metal) * (1.0 - pbr_back);
                    #if defined(PLANT)
                        vec3 translucent_lighting = pbr_sun + ambient_color * GetAmbientContrib(shadow_tex.g) * ambient_mult * env_ambient_mult * rt_ao;
                        #if defined(CROWN_LIGHT) && defined(NATURAL)
                            if (shadow_tex.r < 0.9 && translucent_map.g > 0.002) {
                                // (a leaf just inside the crown is lit through those over it, and theirs is a yellower green)
                                vec3 leaf_dye = mix(vec3(1.0), translucent_map / max(translucent_map.g, 0.001), 0.3);
                                translucent_lighting += GetDirectColor(CrownLight(tex4, world_vert, ws_light) * (1.0 - shadow_tex.r) * CloudShadow(world_vert)) * primary_light_color.a * leaf_dye;
                            }
                        #endif
                        color += translucent_lighting * GammaCorrectFloat(0.6) * translucent_map * (1.0 - pbr_back);
                    #endif
                    #if defined(WATER_HORIZON) || defined(SNOW_EVERYWHERE) || defined(MORE_REFLECT) || defined(BEACH) || defined(SKY_ARK) || defined(WATERFALL_ARENA)
                        Caustics(kBeachLevel, ws_normal, color);
                    #endif
                    color += spec_color;
                    #if defined(RR_WRITES_GUIDES)
                        out_rr_albedo = vec4(clamp(colormap.xyz * (1.0 - pbr_metal), 0.0, 1.0), 0.0);
                        out_rr_specular = vec4(clamp(pbr_back, 0.0, 1.0), 0.0);
                        out_rr_normal = vec4(pbr_normal, roughness);
                    #endif
                #elif defined(PLANT)
                    vec3 spec_color = vec3(0.0);
                    vec3 translucent_lighting = GetDirectColor(shadow_tex.r) * primary_light_color.a;
                    translucent_lighting += ambient_color * GetAmbientContrib(shadow_tex.g) * ambient_mult * env_ambient_mult * rt_ao;
                    translucent_lighting *= GammaCorrectFloat(0.6);
                    #if defined(CARD)
                        vec3 translucent_map = colormap.xyz * card_through.xyz * (1.0 - card.wood);
                    #else
                    vec3 translucent_map = texture(translucency_tex, frag_tex_coords).xyz;
                    #endif
                    #if defined(NATURAL)
                        colormap.xyz = LeafGreen(colormap.xyz * vec3(0.56, 0.66, 0.38));
                        translucent_map = LeafThrough(translucent_map * vec3(0.62, 0.78, 0.30)) * (0.40 + 1.3 * pow(max(0.0, dot(normalize(ws_vertex), ws_light)), 4.0));
                    #endif
                    #if !defined(DETAIL_OBJECT)
                        // (brown leaves let brown light through; bare twigs are wood: none, and nothing green about them)
                        if (dot(winter_leaf, vec4(1.0)) > 0.0) {
                            colormap.xyz = mix(colormap.xyz, dot(colormap.xyz, vec3(0.3, 0.6, 0.1)) * leaf_turned.rgb, leaf_turned.a);
                            translucent_map = winter_leaf.x > 1.5 ? vec3(0.0) : mix(translucent_map, dot(translucent_map, vec3(0.3, 0.6, 0.1)) * leaf_turned.rgb, leaf_turned.a);
                            colormap.xyz *= mix(vec3(1.0), vec3(1.12, 1.10, 0.80), leaf_new);
                        }
                    #endif
                    /*
                    roughness = 0.0;
                    float spec_pow = mix(1200.0, 20.0, pow(roughness,2.0));
                    float reflection_roughness = roughness;
                    roughness = mix(0.00001, 0.9, roughness);
                    float spec = GetSpecContrib(ws_light, ws_normal, ws_vertex, shadow_tex.r,spec_pow);
                    spec *= 100.0* mix(1.0, 0.01, roughness);
                    spec_color = primary_light_color.xyz * vec3(spec);
                    vec3 spec_map_vec = normalize(reflect(ws_vertex,ws_normal));

                    #if defined(NO_REFLECTION_CAPTURE)
                    vec3 reflection_color = vec3(0.0);
                    #else
                    vec3 reflection_color = LookUpReflectionShapes(ref_cap_cubemap, world_vert, spec_map_vec, reflection_roughness * 3.0);
                    #endif
                    spec_color += reflection_color;

                    float spec_amount = 0.0;
                    float glancing = max(0.0, min(1.0, 1.0 + dot(normalize(ws_vertex), ws_normal)));
                    float base_reflectivity = spec_amount;
                    float fresnel = pow(glancing, 4.0) * (1.0 - roughness) * 0.05;
                    float spec_val = mix(base_reflectivity, 1.0, fresnel);
                    spec_amount = spec_val;*/

                    #if defined(SWAMP)
                        if(world_vert.y < kBeachLevel ){
                            float mult = 5.0;
                            float opac = max(0.0, (kBeachLevel - world_vert.y)*mult);
                            opac = min(1.0, opac);
                            //spec_amount = mix(spec_amount, 1.0, 0.1 * opac);
                            roughness *= mix(1.0, 0.2, opac);
                            colormap.xyz *= mix(1.0, 0.3, opac);
                            translucent_map.xyz *= mix(1.0, 0.3, opac);
                        }
                    #endif

                    CalculateLightContrib(diffuse_color, spec_color, ws_vertex, world_vert, ws_normal, roughness, light_val, ambient_mult * env_ambient_mult);
                    diffuse_color *= colormap.xyz;
                    diffuse_color += translucent_lighting * translucent_map;
                    diffuse_color *= instance_color_tint.xyz;

                    #if defined(WATER_HORIZON) || defined(SNOW_EVERYWHERE) || defined(MORE_REFLECT) || defined(BEACH) || defined(SKY_ARK) || defined(WATERFALL_ARENA)
                        Caustics(kBeachLevel, ws_normal, diffuse_color);
                    #endif

                    //vec3 color = mix(diffuse_color, spec_color, spec_amount);
                    vec3 color = diffuse_color;
                #elif defined(WATERFALL)
                    vec3 spec_color = vec3(0.0);

                    CalculateLightContrib(diffuse_color, spec_color, ws_vertex, world_vert, ws_normal, roughness, light_val, ambient_mult * env_ambient_mult);

                    #if defined(WATER_HORIZON) || defined(SNOW_EVERYWHERE) || defined(MORE_REFLECT) || defined(BEACH) || defined(SKY_ARK) || defined(WATERFALL_ARENA)
                        Caustics(kBeachLevel, ws_normal, diffuse_color);
                    #endif

                    vec3 color = diffuse_color;
                #else
                    vec3 spec_color = vec3(0.0);

                    #if defined(CHARACTER)
                        float reflection_roughness = roughness;
                        roughness = mix(0.00001, 0.9, roughness);

                        float spec_pow = 2/pow(max(0.3, roughness), 4.0) - 2.0;
                        float spec = GetSpecContrib(ws_light, ws_normal, ws_vertex, shadow_tex.r,spec_pow);
                        spec *= (spec_pow + 8) / (8 * 3.141592);
                        spec_color = primary_light_color.xyz * vec3(spec);

                        vec3 spec_map_vec = reflect(ws_vertex,ws_normal);

                        #if defined(NO_REFLECTION_CAPTURE)
                            vec3 reflection_color = vec3(0.0);
                        #else
                            vec3 reflection_color = LookUpReflectionShapes(ref_cap_cubemap, world_vert, normalize(spec_map_vec), reflection_roughness*3.0);
                        #endif

                        #if defined(RT_GI)
                        if (rt_gi_here) {
                            // (Overgrowth Online RT: the captured cubemap knows no walls, and on
                            // a volcano level nothing dimmed it: the skin mirrored the open lava
                            // light in a dark cave, a glowing character, brightest at its edges.
                            // The traced light from the reflected direction instead, occluded
                            // and dimmed as the ambient light is)
                            spec_color += RtGiResolve(rt_gi_sh0, rt_gi_sh1, normalize(spec_map_vec)) * GetAmbientContrib(shadow_tex.g) * rt_ao * ambient_mult * env_ambient_mult;
                        } else
                        #endif
                        {
                        #if defined(VOLCANO)
                            spec_color += reflection_color;
                        #else
                            spec_color += reflection_color * ambient_mult * env_ambient_mult;
                        #endif
                        }

                        float glancing = max(0.0, min(1.0, 1.0 + dot(normalize(ws_vertex), ws_normal)));
                        float base_reflectivity = mix(spec_amount * 0.1, 0.03, wet);
                        float fresnel = pow(glancing, 6.0) * (1.0 - roughness * 0.5);
                        fresnel = mix(fresnel, pow(glancing, 5.0), wet);
                        fresnel *= (1.0 + ws_normal.y) * 0.5;

                        float spec_val = mix(base_reflectivity, 1.0, fresnel);
                        spec_amount = spec_val;

                        /*
                        if(!use_amb_cube && !use_3d_tex){
                            CALC_BLOODY_CHARACTER_SPEC
                        } else {
                            float spec = GetSpecContrib(ws_light, ws_normal, ws_vertex, shadow_tex.r,
                                mix(200.0,50.0,(1.0-wetblood)*blood_amount));
                            spec *= 5.0;
                            spec_color = primary_light_color.xyz * vec3(spec) * 0.3;
                            vec3 spec_map_vec = reflect(ws_vertex, ws_normal);
                            spec_color += SampleAmbientCube(ambient_cube_color, spec_map_vec) * 0.2 * max(0.0,(1.0 - blood_amount * 2.0));
                        }
                        */

                    /*
                    #elif defined(ITEM)
                        float reflection_roughness = roughness;
                        roughness = mix(0.00001, 0.9, roughness);
                        float spec_pow = mix(1200.0, 20.0, pow(roughness,2.0));
                        float spec = GetSpecContrib(ws_light, ws_normal, ws_vertex, shadow_tex.r,spec_pow);
                        spec *= 20.0 * mix(1.0, 0.01, roughness);
                        spec_color = primary_light_color.xyz * vec3(spec);
                        vec3 spec_map_vec = reflect(ws_vertex,ws_normal);

                        #if defined(NO_REFLECTION_CAPTURE)
                            vec3 reflection_color = vec3(0.0);
                        #else
                            vec3 reflection_color = LookUpReflectionShapes(ref_cap_cubemap, world_vert, spec_map_vec, reflection_roughness * 3.0);
                        #endif

                        spec_color += reflection_color;
                        float glancing = max(0.0, min(1.0, 1.0 + dot(normalize(ws_vertex), ws_normal)));
                        float base_reflectivity = spec_amount;
                        float fresnel = pow(glancing, 6.0) * mix(0.7, 1.0, blood_amount);
                        float spec_val = mix(base_reflectivity, 1.0, fresnel);
                        spec_amount = spec_val;
                    */
                    #elif defined(METALNESS_PBR) || defined(ITEM) || defined(KEEP_SPEC) || defined(TERRAIN) || ((defined(RAINY) || defined(WET) || defined(SWAMP) || defined(BEACH) || defined(WATER_HORIZON) || defined(WATERFALL_ARENA) || defined(VOLCANO) || defined(SKY_ARK) || defined(SNOW_EVERYWHERE) || defined(SNOW_EVERYWHERE2) || defined(SNOW_EVERYWHERE3) || defined(DAMP_FOG) || defined(SWAMP2)) && !defined(WATER))
                        #if defined(RAINY) || defined(WET)
                            {
                                float sponge = 1.0 - preserve_wetness;

                                #if !defined(TERRAIN)
                                    roughness *= mix(0.3, 1.0, sponge);
                                #else
                                    roughness *= mix(0.3, 1.0, mix(min(1.0, length(ws_vertex)*0.1), 1.0, sponge));
                                #endif

                                #if defined(RAINY)
                                    ws_normal.y *= 1.0+noise(world_vert.xz*33.0+vec2(time*10.0,0.0))*0.25 * (1.0 - sponge);
                                    ws_normal.y *= 1.0+noise(world_vert.xz*17.0+vec2(time*-10.0,time * 4.0))*0.2 * (1.0 - sponge);
                                    ws_normal = normalize(ws_normal);
                                #endif
                            }
                        #endif

                        #if defined(BEACH)
                            if(world_vert.y < kBeachLevel ){
                                float mult = 5.0;
                                float opac = min(1.0, max(0.0, (kBeachLevel - world_vert.y)*mult));

                                if(opac > 5.0){
                                    opac = 0.0;
                                }

                                //spec_amount = mix(spec_amount, 1.0, 0.1 * opac);
                                roughness *= mix(1.0, 0.0, opac);
                                colormap.xyz *= mix(1.0, 0.5, opac);
                            }
                        #endif

                        #if defined(CAVE_ARENA)
                            spec_amount += 0.2 / (1.0 + length(ws_vertex) * 0.2);
                        #endif

                        #if defined(SWAMP) || defined(SWAMP2) || defined(CAVE_ARENA)
                            float opac = 0.0;

                            if(world_vert.y < kBeachLevel ){
                                #if defined(CAVE_ARENA)
                                    float mult = 10.0;
                                #else
                                    float mult = 5.0;
                                #endif

                                opac = max(0.0, (kBeachLevel - world_vert.y)*mult);
                                opac = min(1.0, opac);
                            }

                            colormap.xyz *= mix(1.0, 0.3, opac);

                            #if !defined(TERRAIN)
                                opac = max(opac, 0.7);
                            #endif

                            roughness *= mix(1.0, 0.0, opac);
                        #endif

                        #if defined(DAMP_FOG) || defined(WATERFALL_ARENA)
                            float opac = 0.6;

                            #if defined(TERRAIN)
                                opac *= 0.5;
                            #endif

                            roughness *= mix(1.0, 0.2, opac);
                            colormap.xyz *= mix(1.0, 0.3, opac);
                        #endif

                        #if defined(WATER_HORIZON)
                            if(world_vert.y < kBeachLevel ){
                                float mult = 1.0;
                                float opac = max(0.0, (kBeachLevel - world_vert.y)*mult);
                                opac = min(1.0, opac);
                                //spec_amount = mix(spec_amount, 1.0, 0.1 * opac);
                                roughness *= mix(1.0, 0.2, opac);
                                colormap.xyz *= mix(1.0, 0.3, opac);
                            }

                            const float kTintHeight = kBeachLevel+6;

                            if(world_vert.y < kTintHeight ){
                                float mult = 0.2;
                                float opac = max(0.0, (kTintHeight - world_vert.y)*mult);
                                opac -= pow(max(0.0, ws_normal.y),2.0);
                                opac = max(0.0, min(1.0, opac));
                                colormap.xyz *= mix(vec3(1.0), vec3(122/255.0, 89/255.0, 30/255.0), opac*0.8);
                            }
                        #endif

                        #if defined(SKY_ARK)
                            if(world_vert.y < kBeachLevel ){
                                float mult = 0.5;
                                float opac = max(0.0, (kBeachLevel - world_vert.y)*mult);
                                opac = min(1.0, opac);
                                //spec_amount = mix(spec_amount, 1.0, 0.1 * opac);
                                roughness *= mix(1.0, 0.2, opac);
                                colormap.xyz *= mix(1.0, 0.3, opac);
                            }

                            const float kTintHeight = 170.0;

                            if(world_vert.y < kTintHeight ){
                                float mult = 0.02;
                                float opac = 1.0;
                                opac -= (ws_normal.y*0.9+ws_normal.z*0.4);
                                opac *= 0.5+((noise((world_vert.xz+vec2(world_vert.y*0.05,0.0))*5.0)+1.0)*0.5);
                                opac *= max(0.0, (kTintHeight - world_vert.y)*mult);
                                opac *= 0.7;
                                opac = min(1.0, opac);
                                colormap.xyz *= mix(vec3(1.0), vec3(122/255.0, 89/255.0, 30/255.0), opac*0.8);
                            }
                        #endif

                        #if defined(ITEM)
                            spec_amount = GammaCorrectFloat(spec_amount);

                            colormap.xyz = mix(colormap.xyz, blood_tint * 0.4, blood_amount);
                            spec_amount = mix(spec_amount, 0.0, blood_amount);
                            roughness = mix(roughness, 0.0, blood_amount * 0.2);
                        #endif

                        #if defined(VOLCANO)
                            roughness = max(0.0, 1.0 - colormap.x * 2.0);
                        #endif

                        float reflection_roughness = roughness;
                        roughness = mix(0.00001, 0.9, roughness);
                        float metalness = pow(spec_amount, 0.3);

                        /*#if defined(ITEM)
                            spec_amount = mix((1.0 - roughness) * 0.15, 1.0, metalness);
                        #endif*/

                        float spec_pow = 2/pow(max(0.25, roughness), 4.0) - 2.0;
                        float spec = GetSpecContrib(ws_light, ws_normal, ws_vertex, shadow_tex.r,spec_pow);
                        spec *= (spec_pow + 8) / (8 * 3.141592);
                        spec_color = primary_light_color.xyz * vec3(spec);

                        #if defined(SWAMP)
                            spec_color *= 0.1;
                        #endif

                        vec3 spec_map_vec = normalize(reflect(ws_vertex,ws_normal));

                        #if defined(NO_REFLECTION_CAPTURE)
                            vec3 reflection_color = vec3(0.0);
                        #else
                            vec3 reflection_color = LookUpReflectionShapes(ref_cap_cubemap, world_vert, spec_map_vec, min(2.5, reflection_roughness * 5.0));
                        #endif
                        #if defined(RT_GI)
                            // (Overgrowth Online RT: the captured cubemap knows no walls: at a
                            // grazing angle the Fresnel turned the skin into a mirror of the open
                            // capture, a glowing outline in a cave. The traced light from the
                            // reflected direction instead, occluded as the ambient is)
                            if (rt_gi_here) {
                                reflection_color = RtGiResolve(rt_gi_sh0, rt_gi_sh1, spec_map_vec) * GetAmbientContrib(shadow_tex.g) * rt_ao;
                            }
                        #endif
                        #if defined(RT_REFLECTIONS)
                            // (this path dims the whole reflection after, as the captured one wants: the
                            // traced one has its own dimming where it hit, so it's undone for that part)
                            #if defined(VOLCANO)
                                float rt_dim = max(ambient_mult, 0.05);
                            #else
                                float rt_dim = max(ambient_mult * env_ambient_mult, 0.05);
                            #endif
                            reflection_color = RtReflection(world_vert, ws_normal, spec_map_vec, reflection_roughness, reflection_color * rt_dim) / rt_dim;
                        #endif

                        // Disabled in case ambient_cube_color is not initialized
                        //reflection_color = mix(reflection_color, SampleAmbientCube(ambient_cube_color, spec_map_vec), max(0.0, reflection_roughness * 2.0 - 1.0));

                        #if defined(VOLCANO)
                            spec_color += reflection_color * ambient_mult;
                        #else
                            spec_color += reflection_color * ambient_mult * env_ambient_mult;
                        #endif

                        float glancing = max(0.0, min(1.0, 1.0 + dot(normalize(ws_vertex), ws_normal)));
                        float base_reflectivity = spec_amount;
                        float fresnel = pow(glancing, 4.0) * (1.0 - roughness) * mix(0.5, 1.0, metalness);
                        float spec_val = mix(base_reflectivity, 1.0, fresnel);
                        spec_amount = spec_val;

                        #if defined(VOLCANO)
                            spec_amount *= ambient_mult;
                        #else
                            spec_amount *= ambient_mult * env_ambient_mult;
                        #endif

                        //out_color.xyz = vec3(colormap.xyz);
                        //out_color.a = 1.0;
                        //return;
                    #else // Standard envobject
                        #if defined(WATER)
                            roughness = instance_color_tint.x * 0.3;
                            spec_amount = 0.03;
                            //colormap.xyz = vec3(0.0, 0.01, 0.01);
                            colormap.xyz = vec3(0.02, 0.03, 0.02);

                            #if defined(SWAMP)
                                colormap.xyz = vec3(188/255.0, 152/255.0, 98/255.0) * 0.05;
                            #endif

                            float spec_pow = 2500;

                            if(!gl_FrontFacing){
                                ws_normal *= -1.0;
                            }
                        #else
                            float spec_pow = mix(1200.0, 20.0, pow(roughness,2.0));
                        #endif

                        float reflection_roughness = roughness;
                        roughness = mix(0.00001, 0.9, roughness);
                        float spec = GetSpecContrib(ws_light, ws_normal, ws_vertex, shadow_tex.r,spec_pow);

                        #if defined(WATER)
                            spec *= 15.0;
                        #else
                            spec *= 100.0* mix(1.0, 0.01, roughness);
                        #endif

                        spec_color = primary_light_color.xyz * vec3(spec);
                        #if defined(LIVE_WATER)
                        {
                            // (the glint of the sun, 2.4 times itself on such maps: its light, not its picture)
                            vec3 live_view = -normalize(ws_vertex);
                            vec2 live_slope = -ws_normal.xz / max(0.2, abs(ws_normal.y));
                            spec_color = GetDirectColor(shadow_tex.r) * primary_light_color.a * 0.42 * WaterGlint(ws_light, live_view, live_slope, water_here.rough);
                        }
                        #endif
                        vec3 spec_map_vec = normalize(reflect(ws_vertex,ws_normal));

                        #if defined(SCREEN_SPACE_REFLECTION) && defined(WATER)
                            vec3 reflection_color = screen_space_reflect;
                        #else
                            #if defined(NO_REFLECTION_CAPTURE)
                                vec3 reflection_color = vec3(1.0);
                            #else
                                vec3 reflection_color = LookUpReflectionShapes(ref_cap_cubemap, world_vert, spec_map_vec, reflection_roughness * 3.0) * ambient_mult * env_ambient_mult;
                            #endif
                            #if defined(RT_GI) && !defined(WATER)
                                // (the same: the traced light from the reflected direction, not the capture's)
                                if (rt_gi_here) {
                                    reflection_color = RtGiResolve(rt_gi_sh0, rt_gi_sh1, spec_map_vec) * GetAmbientContrib(shadow_tex.g) * rt_ao * ambient_mult * env_ambient_mult;
                                }
                            #endif
                            #if defined(RT_REFLECTIONS)
                                reflection_color = RtReflection(world_vert, ws_normal, spec_map_vec, reflection_roughness, reflection_color);
                            #endif
                        #endif

                        spec_color += reflection_color;

                        float glancing = max(0.0, min(1.0, 1.0 + dot(normalize(ws_vertex), ws_normal)));
                        float base_reflectivity = spec_amount;

                        #if defined(WATER)
                            float fresnel;

                            if(!gl_FrontFacing){
                                fresnel = pow(glancing, 0.2);
                            } else {
                                fresnel = 0.8 * pow(max(0.0, 1.0 + dot(normalize(ws_vertex), ws_normal)), 5.0);

                                #if defined(MORE_REFLECT)
                                    fresnel = pow(1.0 + dot(normalize(ws_vertex), ws_normal), 2.0);
                                #endif

                                #if defined(CAVE_ARENA)
                                    fresnel = pow(1.0 + dot(normalize(ws_vertex), ws_normal), 3.0);
                                #endif
                            }

                            float spec_val = mix(base_reflectivity, 1.0, fresnel);
                            #if defined(LIVE_WATER)
                                if (water_lake.w <= 0.0) {
                                    spec_val = WaterSheen(clamp(-dot(normalize(ws_vertex), ws_normal), 0.0, 1.0), water_here.rough) * mix(1.0, 0.55, water_here.ice);
                                }
                            #endif
                            spec_amount = 1.0;

                            //out_color.xyz = reflection_color;
                            //return;
                        #else
                            float fresnel = pow(glancing, 4.0) * (1.0 - roughness) * 0.05;
                            float spec_val = mix(base_reflectivity, 1.0, fresnel);
                            spec_amount = spec_val;
                        #endif
                    #endif

                    #if !defined(WATER)
                        #if defined(METALNESS_PBR)
                            colormap.xyz *= instance_color_tint.xyz;
                        #elif !defined(ALPHA) && !defined(DETAILMAP4) && !defined(CHARACTER) && !defined(ITEM)
                            colormap.xyz *= mix(vec3(1.0),instance_color_tint.xyz,normalmap.a);
                        #endif
                    #endif

                    #if defined(DAMP_FOG) || defined(RAINY) || defined(MISTY) || defined(VOLCANO) || defined(WATERFALL_ARENA) || defined(SKY_ARK) || defined(SHADOW_POINT_LIGHTS)
                        ambient_mult *= env_ambient_mult;
                    #endif

                    CalculateLightContrib(diffuse_color, spec_color, ws_vertex, world_vert, ws_normal, roughness, light_val, ambient_mult);

                    #if defined(WATER_HORIZON) || defined(MORE_REFLECT) || defined(SNOW_EVERYWHERE) || defined(BEACH) || defined(SKY_ARK) || defined(WATERFALL_ARENA)
                        Caustics(kBeachLevel, ws_normal, diffuse_color);
                    #endif

                    #if defined(METALNESS_PBR) || defined(ITEM)
                        spec_color = mix(spec_color, spec_color * colormap.xyz, metalness);
                    #endif

                    vec3 color = mix(diffuse_color * colormap.xyz, spec_color, spec_amount);
                    #if defined(RR_WRITES_GUIDES)
                        // (Overgrowth Online RT: Ray Reconstruction's guides, as the colour is made)
                        out_rr_albedo = vec4(clamp(colormap.xyz * (1.0 - spec_amount), 0.0, 1.0), 0.0);
                        out_rr_specular = vec4(vec3(clamp(spec_amount, 0.0, 1.0)), 0.0);
                        out_rr_normal = vec4(normalize(ws_normal), clamp(roughness, 0.0, 1.0));
                    #endif

                    #if defined(INSTANCED_MESH) && defined(WATERFALL)
                        if(instance_color_tint[3] == -1.0){
                            color *= 2.0; // Make armor twice as bright on waterfall level, not sure why it's too dark otherwise
                        }
                    #endif
                #endif

                #if defined(CHARACTER)
                    // Add rim highlight
                    vec3 view = normalize(ws_vertex*-1.0);
                    float back_lit = max(0.0,dot(normalize(ws_vertex),ws_light));
                    float rim_lit = max(0.0,(1.0-dot(view,ws_normal)));
                    rim_lit *= pow((dot(ws_light,ws_normal)+1.0)*0.5,0.5);
                    #if defined(FUR_SHELL)
                        color += FurShine(normalize(fur_along), fur_skin_n, view, ws_light, GetDirectColor(shadow_tex.r) * primary_light_color.a, colormap.xyz, fur_up, fur_id, 0.35 * (1.0 - body_dull), fur_told) * (1.0 - 0.8 * body_dull);
                    #else
                    color += vec3(back_lit*rim_lit) * (1.0 - body_dull) * (1.0 - blood_amount) * normalmap.a * primary_light_color.xyz * primary_light_color.a * shadow_tex.r * mix(vec3(1.0), colormap.xyz, 0.8);
                    #endif

                    // (an arena team's: a little light of its own for dark places, more where there's light)
                    if(team_look.a > 0.0) {
                        float team_edge = pow(1.0 - max(0.0, dot(view, ws_normal)), 2.5);
                        color += team_look.rgb * team_look.rgb * (team_look.a * team_edge * (0.06 + 0.5 * dot(diffuse_color, vec3(0.2126, 0.7152, 0.0722))));
                    }
                #endif

                //CALC_HAZE
                //AddHaze(color, ws_vertex, spec_cubemap);

                /*
                #if defined(CHARACTER)
                    out_color.xyz = vec3(roughness);
                    out_color.xyz = LookupCubemapSimpleLod(spec_map_vec, tex2, roughness * 5.0);

                    out_color.xyz = vec3(spec_color);
                #endif*/
                /*

                #if defined(CHARACTER)
                    vec3 spec_map_vec = reflect(ws_vertex,ws_normal);
                    float fresnel = dot(ws_normal, normalize(ws_vertex));
                    out_color.xyz = mix(textureLod(spec_cubemap,spec_map_vec,1.0).xyz, textureLod(spec_cubemap,ws_normal,5.0).xyz, 0.0);//max(0.0, min(1.0, pow(fresnel * -1.0, 2.0))));
                    out_color.xyz = textureLod(spec_cubemap,ws_vertex + ws_normal,0.0).xyz;
                #endif*/

                #if defined(ITEM)
                    // out_color.xyz = spec_color.xyz;
                #endif

                #if defined(WATER) // Handle water transparency, refraction, fog
                    #if !defined(SIMPLE_WATER)
                        vec4 proj_test_point = (projection_view_mat * vec4(world_vert, 1.0));
                        proj_test_point /= proj_test_point.w;
                        proj_test_point.xy += vec2(1.0);
                        proj_test_point.xy *= 0.5;
                        // proj_test_point is now world position in screen space
                        float flat_depth = LinearizeDepth(textureLod(tex18, proj_test_point.xy, 0.0).r);
                        float old_depth = flat_depth - water_depth;
                        // old_depth is now the amount of water we are looking through
                        const float refract_mult = 1.0;
                        vec2 distort = vec2(base_water_offset.xy) / max(0.1, instance_color_tint[1]);
                        distort *= max(0.0, min(old_depth, 1.0) ); // Scale refraction based on depth
                        distort /= (water_depth * 1.0 + 0.3); // Reduce refraction based on camera distance from water
                        distort *= refract_mult; // Arbitrarily control refraction amount
                        proj_test_point.xy += distort;

                        float depth = LinearizeDepth(textureLod(tex18, proj_test_point.xy, 0.0).r) - water_depth;

                        { // Prevent objects above the water from bleeding into the refraction
                            if(depth < 0.25){
                                proj_test_point.xy -= distort * 0.5;
                                depth = LinearizeDepth(textureLod(tex18, proj_test_point.xy, 0.0).r) - water_depth;
                            }

                            if(depth < 0.125){
                                proj_test_point.xy -= distort * 0.5;
                                depth = LinearizeDepth(textureLod(tex18, proj_test_point.xy, 0.0).r) - water_depth;
                            }
                        }

                        vec3 under_water = textureLod(tex17, proj_test_point.xy, 0.0).xyz; // color texture from opaque objects
                        vec3 water_bed = under_water;  // (Overgrowth Online: what shows through where it is shallowest)

                        #if defined(LIVE_WATER)
                        if (water_lake.w <= 0.0) {  // (a stream may well lie higher than the eye)
                            // Overgrowth Online: how far the light goes through it, down and back up
                            vec3 water_way = normalize(ws_vertex);
                            float along = length(ws_vertex) / max(0.01, water_depth);
                            float seen_flat = max(0.0, old_depth) * along;
                            // (bent as its slope bends the look into it)
                            vec2 bent = water_here.slope * (min(seen_flat, 2.5) * 0.25 * (1.0 - water_here.ice));
                            vec4 bent_at = projection_view_mat * vec4(world_vert + water_way * seen_flat + vec3(-bent.x, 0.0, -bent.y), 1.0);
                            vec2 bent_uv = clamp(bent_at.xy / bent_at.w * 0.5 + 0.5, vec2(0.001), vec2(0.999));
                            float seen = (LinearizeDepth(textureLod(tex18, bent_uv, 0.0).r) - water_depth) * along;
                            vec3 bed = seen > 0.02 ? textureLod(tex17, bent_uv, 0.0).xyz : textureLod(tex17, gl_FragCoord.xy / vec2(textureSize(tex18, 0)), 0.0).xyz;
                            seen = seen > 0.02 ? seen : seen_flat;
                            depth = seen;
                            float deep = seen * clamp(abs(dot(water_way, ws_normal)), 0.05, 1.0);
                            // the waves gather the sun's light in lines on the bed
                            vec2 bed_at = world_vert.xz + water_way.xz * seen;
                            float gathered = 0.0;
                            if (water_map.z > 0.0 && deep < 6.0 && length(ws_vertex) < 60.0) {
                                vec2 up_at = bed_at + ws_light.xz / max(0.3, ws_light.y) * 0.75 * deep;
                                vec3 bed_much = WaterNow(up_at).xyz * WaterRoom(WaterMap(up_at).y);
                                float bends = 0.25 * deep * (textureLod(tex36, up_at * water_tiles.x, 0.5).w * bed_much.y + textureLod(tex37, up_at * water_tiles.y, 1.0 + deep * 0.7).w * bed_much.z * 0.8);
                                gathered = clamp(1.0 / max(0.28, abs(1.0 + bends)) - 1.0, -0.45, 2.2) * smoothstep(0.03, 0.4, deep) * smoothstep(6.0, 2.0, deep) * smoothstep(60.0, 30.0, length(ws_vertex));
                                gathered *= shadow_tex.r * smoothstep(0.05, 0.35, ws_light.y) * (1.0 - water_here.ice);
                            }
                            bed *= 1.0 + 0.75 * gathered;
                            #if defined(BROOK)
                                // (clear, from the hills; muddy after rain as the river is)
                                vec3 takes = mix(water_takes.xyz, vec3(0.25, 0.081, 0.115) + 0.6 * water_gives.w * vec3(0.9, 1.2, 1.7), brook_river);
                                vec3 gives = mix(water_gives.xyz, vec3(0.0060, 0.0056, 0.0056) + 0.6 * water_gives.w * vec3(0.085, 0.066, 0.040), brook_river);
                            #else
                                vec3 takes = water_takes.xyz, gives = water_gives.xyz;
                            #endif
                            vec3 through = exp(-takes * (seen + deep));
                            vec3 body = bed * through + diffuse_color * gives * (1.0 - exp(-takes * 2.2 * seen)) / takes * 0.42;
                            // (a wave between the eye and the sun is lit through)
                            body += GetDirectColor(shadow_tex.r) * primary_light_color.a * gives / takes * exp(-takes * 0.6) * (1.6 * WaveLets(water_here.slope, water_way, ws_light) * (1.0 - water_here.ice));
                            float froth = texture(tex1, world_vert.xz * 0.23 + water_here.slope * 0.05).r;
                            // (at the rim of a wave that runs up the bank)
                            float rim = water_here.wash * mix(0.42, 0.80, noise(world_vert.xz * 0.9)) * smoothstep(0.085, 0.012, deep);
                            float extra = clamp(max(water_here.foam + extra_froth * 0.6, rim), 0.0, 1.0);
                            #if defined(BROOK)
                            {   // white where it falls, in streaks along the stream, and a little wherever something stands in it
                                float streaks = BrookFlow(tex1, brook_at, vec2(0.62, 0.23), brook_speed, brook_lod).r * 0.65 + BrookFlow(tex1, brook_at, vec2(1.7, 0.75), brook_speed * 1.2, brook_lod).r * 0.35;
                                float falling = smoothstep(0.10, 0.55, brook_fall);
                                float shallow = (1.0 - smoothstep(0.02, 0.13, deep)) * smoothstep(0.03, 0.25, brook_fall);
                                float white = smoothstep(0.60 - 0.12 * falling, 0.76 - 0.10 * falling, streaks + 0.07 * shallow) * max(falling, 0.5 * shallow);
                                body = mix(body, diffuse_color * 0.42, clamp(white * brook_river, 0.0, 0.85));
                                // threads and patches of foam that go down with it, the more the steeper it is
                                float turn = time / kBrookCarry, p = fract(turn), q = fract(turn + 0.5);
                                float threads = noise(vec2(brook_at.x * 1.9, (brook_at.y + brook_speed * time) * 0.33));
                                float much = max(extra * brook_river, (0.62 * falling + smoothstep(0.02, 0.12, brook_fall) * 0.42 * smoothstep(0.15, 0.75, threads)) * brook_river);
                                vec2 lace_at = brook_at * vec2(1.7, 0.95);
                                float near_lace = smoothstep(0.42, 0.10, length(fwidth(lace_at)));
                                float lace = mix(FoamLace(much, lace_at + vec2(0.0, 0.95 * brook_speed * kBrookCarry * p) + vec2(3.7, 1.9) * floor(turn), streaks, near_lace),
                                                 FoamLace(much, lace_at + vec2(0.0, 0.95 * brook_speed * kBrookCarry * q) + vec2(2.3, 5.1) * floor(turn + 0.5), streaks, near_lace), abs(p * 2.0 - 1.0));
                                body = mix(body, diffuse_color * 0.44, 0.85 * lace);
                                extra *= 1.0 - brook_river;  // (toward its mouth the river's own foam: no edge where they meet)
                            }
                            #endif
                            vec3 whole = mix(body, color.xyz, spec_val);
                            if (extra > 0.01) {
                                whole = mix(whole, diffuse_color * 0.46, WaterFoam(extra, froth, world_vert.xz, water_here) * 0.90);
                            }
                            if (water_here.ice > 0.0) {
                                vec3 frozen = mix(WaterIce(body, world_vert.xz, water_here, diffuse_color, water_way, ws_light, shadow_tex.r), color.xyz, spec_val * (1.0 - smoothstep(0.25, 0.7, water_ice.z)));
                                whole = mix(whole, frozen, water_here.ice);
                            }
                            // (at its very edge there is nothing of it left: no line along the bank)
                            color.xyz = mix(water_bed, whole, smoothstep(0.0, mix(0.05, 0.012, water_here.wash), deep));
                        } else if (ws_vertex.y > 0.0) {
                            // from below: a round window to what is above, about straight up; past it the water itself, mirrored
                            vec3 up_way = normalize(ws_vertex);
                            float steep = clamp(dot(up_way, normalize(vec3(-water_here.slope.x, 1.0, -water_here.slope.y))), 0.0, 1.0);
                            vec2 bent_uv = clamp(gl_FragCoord.xy / vec2(textureSize(tex18, 0)) + water_here.slope * 0.12, vec2(0.002), vec2(0.998));
                            color.xyz = mix(WaterDeep(0.3) * (1.0 - 0.45 * water_here.ice), textureLod(tex17, bent_uv, 0.0).xyz * (1.0 - 0.6 * water_here.ice), smoothstep(0.64, 0.74, steep));
                        } else
                        #endif
                        if(gl_FrontFacing){ // Only add foam and fog if water is viewed from outside of water
                            //#if !defined(NO_DECALS)
                            #if defined(SWAMP)
                                under_water = mix(under_water, diffuse_color * colormap.xyz, max(0.0, min(1.0, pow(depth * 2.0 * instance_color_tint[2], 0.2)))); // Add fog
                            #elif defined(CAVE_ARENA)
                                under_water = mix(under_water, diffuse_color * colormap.xyz * 3.0, max(0.0, min(1.0, pow(depth * 8.0 * instance_color_tint[2], 0.2)))); // Add fog
                            #elif defined(BROOK)
                                under_water = mix(under_water, diffuse_color * colormap.xyz, mix(1.0, 0.62, brook_river) * max(0.0, min(1.0, pow(depth * 0.3 * instance_color_tint[2], 0.2)))); // (clear, to its bed; as the river's at its mouth)
                            #else
                                under_water = mix(under_water, diffuse_color * colormap.xyz, max(0.0, min(1.0, pow(depth * 0.3 * instance_color_tint[2], 0.2)))); // Add fog
                            #endif
                            //#endif

                            #if !defined(SWAMP) && !defined(RAINY)
                                float min_depth = -0.3;
                                float max_depth = 0.1;
                                float foam_detail = texture(tex0, (world_vert.xz + normalize(vec2(0.0, 1.0))*time*water_speed)*5.0).y +
                                texture(tex0, (world_vert.xz * 0.5 + normalize(vec2(1.0, 0.0))*time*water_speed)*7.0).y;
                                foam_detail *= 0.5;
                                #if defined(BROOK)
                                    foam_detail = mix(foam_detail, BrookFlow(tex0, brook_at, vec2(1.1, 0.6), brook_speed * 0.6, brook_lod).y +
                                                                   0.6 * (1.0 - smoothstep(0.04, 0.3, brook_fall)), brook_river);  // (no rim of foam where it is still)
                                #endif
                                foam_detail = min(1.0, foam_detail+0.3);

                                if(depth < max_depth && depth > min_depth && abs(old_depth - depth) < 0.1){ // Blend in foam
                                    if(depth > 0.0){
                                        under_water = mix(diffuse_color * 0.3, under_water, min(1.0, depth/max_depth + foam_detail));
                                    } else {
                                        under_water = mix(diffuse_color * 0.3, under_water, depth/-min_depth);
                                    }
                                }
                            #endif

                            color.xyz = mix(under_water, color.xyz, spec_val);

                            if(depth < length(ws_vertex) * 0.05){
                                float a = dFdx(depth);
                                float b = dFdy(depth);
                                float meniscus = min(1.0, max(0.0, 1.0 - depth / length(vec3(a,b,0)) * 0.5));
                                //meniscus *= max(0.0, 1.0 - abs(a) * 1000);

                                #if defined(CAVE_ARENA)
                                    color.xyz *= 1.0 + meniscus * 0.75;
                                #elif !defined(BROOK)  // (there a bright line along the whole bank)
                                    color.xyz += diffuse_color * meniscus * 0.05;
                                #endif
                            }

                            {
                                vec2 temp_tex_coords = world_vert.xz * 0.1;
                                temp_tex_coords.x += sin(world_vert.x*4.0 + time * 2.0) * 0.004;
                                temp_tex_coords.y += sin(world_vert.z*4.0 + time * 2.6) * 0.004;
                                temp_tex_coords.x += ws_normal.x * 0.02;
                                temp_tex_coords.y += ws_normal.z * 0.02;

                                #if defined(WATERFALL_ARENA) && !defined(NO_WATER_SCROLL)
                                    temp_tex_coords.y += time * 0.4;
                                #endif

                                #if defined(WATER_FROTH_SCROLL_X_SLOW)
                                    temp_tex_coords.x -= time * 0.1;
                                #endif

                                vec3 temp_color = texture(tex1, temp_tex_coords).xyz;

                                #if defined(DIRECTED_WATER_DECALS)
                                    color.xyz = mix(color.xyz, diffuse_color * 4.0, pow(extra_froth, 1.0));
                                #else
                                    color.xyz = mix(color.xyz, diffuse_color * temp_color, pow((extra_froth * temp_color.r), 1.5));
                                #endif
                                #if defined(BROOK)
                                {   // white where it falls, in streaks along the stream, and a little wherever something stands in it
                                    float streaks = BrookFlow(tex1, brook_at, vec2(0.62, 0.23), brook_speed, brook_lod).r * 0.65 + BrookFlow(tex1, brook_at, vec2(1.7, 0.75), brook_speed * 1.2, brook_lod).r * 0.35;
                                    float falling = smoothstep(0.10, 0.55, brook_fall);
                                    float shallow = (1.0 - smoothstep(0.02, 0.13, depth)) * smoothstep(0.03, 0.25, brook_fall);
                                    // (the pattern lies between 0.4 and 0.7)
                                    float white = smoothstep(0.60 - 0.12 * falling, 0.76 - 0.10 * falling, streaks + 0.07 * shallow) * max(falling, 0.5 * shallow);
                                    color.xyz = mix(color.xyz, diffuse_color * 0.42, clamp(white * brook_river, 0.0, 0.85));
                                }
                                #endif
                            }
                            #if defined(BROOK) || defined(NATURAL)
                                // (Overgrowth Online: where it is only a little deep it shows its bed, its sheen and tint
                                // and its rim of foam gone, as water does at its edge: no line along the bank, user 12-21)
                                #if defined(BROOK)
                                    color.xyz = mix(water_bed, color.xyz, smoothstep(0.0, 0.08, depth));
                                #else
                                    color.xyz = mix(water_bed, color.xyz, smoothstep(0.0, 0.25, depth));
                                #endif
                            #endif

                            //out_color.xyz = vec3(old_depth);
                            //out_color.xyz = vec3(max(0.0, min(1.0, pow(depth * 0.1,0.8))));
                        } else {
                            color.xyz *= 0.1;
                            color.xyz = mix(under_water, color.xyz, spec_val);
                        }
                    #else
                        color.xyz = mix(diffuse_color * colormap.xyz, color.xyz, spec_val);

                        {
                            vec2 temp_tex_coords = world_vert.xz * 0.1;
                            temp_tex_coords.x += sin(world_vert.x*4.0 + time * 2.0) * 0.004;
                            temp_tex_coords.y += sin(world_vert.z*4.0 + time * 2.6) * 0.004;
                            temp_tex_coords.x += ws_normal.x * 0.02;
                            temp_tex_coords.y += ws_normal.z * 0.02;

                            #if defined(WATERFALL_ARENA)
                                temp_tex_coords.y += time * 0.4;
                            #endif

                            vec3 temp_color = texture(tex1, temp_tex_coords).xyz;

                            #if defined(DIRECTED_WATER_DECALS)
                                color.xyz = mix(color.xyz, diffuse_color * 4.0, pow(extra_froth, 1.0));
                            #else
                                color.xyz = mix(color.xyz, diffuse_color * temp_color, pow((extra_froth * temp_color.r), 1.5));
                            #endif
                        }
                    #endif

                #endif  // WATER

                #if defined(SNOWY) || ( (defined(SNOW_EVERYWHERE2) || defined(SNOW_EVERYWHERE3) ) && defined(TERRAIN))
                    // Snow sparkle
                    if(old_spec * preserve_wetness > 0.4 && sin((world_vert.x - cam_pos.x * 0.5)*20.0) > 0.0 && sin((world_vert.z - cam_pos.z * 0.5)*13.0) > 0.0 && sin((world_vert.y - cam_pos.y * 0.5)*15.0) > 0.0){
                        color.xyz += reflection_color * 1.5;//vec3(1.0);
                        color.xyz += GetDirectColor(shadow_tex.r) * primary_light_color.a * 1.5;//vec3(1.0);
                    }
                #endif


                float haze_amount = GetHazeAmount(ws_vertex, haze_mult);
                vec3 fog_color;

                if(use_3d_tex){
                    fog_color = SampleAmbientCube(ambient_cube_color, normalize(ws_vertex) * -1.0);
                    /*
                    #if defined(CAN_USE_3D_TEX)
                        vec3 dir = normalize(ws_vertex) * -1.0;
                        vec3 sample_color;
                        fog_color = vec3(0.0);

                        for(int i=0; i<10; ++i){
                            Query3DTexture(sample_color, mix(cam_pos, world_vert, (i+1)/10.0), dir);
                            fog_color += sample_color;
                        }

                        fog_color /= 10.0;
                    #endif*/
                } else if(!use_amb_cube){
                    float val = min(5.0, 5.0 / (length(ws_vertex)*0.01+1.0) + haze_mult * 50.0);

                    #if defined(VOLCANO)
                        val = 5.0;
                    #endif

                    #if defined(MISTY) || defined(RAINY) || defined(WET) || defined(MISTY2) || (defined(WATER_HORIZON) && !defined(ALT2)) || defined(SKY_ARK) || defined(WATERFALL_ARENA)
                        val = 3.0;
                    #endif

                    fog_color = textureLod(spec_cubemap, ws_vertex, val).xyz;
                } else {
                    fog_color = SampleAmbientCube(ambient_cube_color, ws_vertex * -1.0);
                }

                #if defined(WATER_HORIZON) && defined(ALT2)
                    fog_color = mix(fog_color, vec3(1.0), max(0.0, min(1.0, length((cam_pos+ws_vertex).xz)/200.0-2)));
                #endif

                #if defined(SNOW_EVERYWHERE2)
                    fog_color = vec3(1.0);
                #endif

                fog_color *= GetFogColorMult();

                #if !defined(TERRAIN) && !defined(CHARACTER) && !defined(ITEM)
                    #if defined(EMISSIVE)
                        color.xyz = colormap.xyz * instance_color_tint.xyz;
                        //}
                    #endif
                #endif

                #if defined(MAGMA_FLOOR)
                    vec2 temp_tex_coords = world_vert.xz * 0.2;
                    temp_tex_coords.x += sin(world_vert.x*4.0 + time * 2.0) * 0.004;
                    temp_tex_coords.y += sin(world_vert.z*4.0 + time * 2.6) * 0.004;
                    vec2 frag_tex_coordsB = temp_tex_coords;                            //copy the variable
                    frag_tex_coordsB.x += time * 0.05;     //makes texture move back and fourth
                    //frag_tex_coordsB.y += sin(frag_tex_coordsB.x + time * 1) * 0.02;

                    float offset = fractal(world_vert.xz * 0.2);
                    float vec = (fractal(world_vert.xz * 1)+0.7)*0.7;
                    vec = (vec*vec*(3-2*vec));
                    vec = (vec*vec*(3-2*vec));
                    vec = (vec*vec*(3-2*vec));
                    vec3 temp_color = mix(texture(tex0, temp_tex_coords + vec2(offset*0.2)).xyz, texture(tex0, temp_tex_coords.yx*0.8+vec2(0.5,0.5)-vec2(offset*0.2)).xyz, vec);

                    color.xyz = temp_color * 16.0 * mix(1.0, texture(tex1, frag_tex_coordsB).a, pow(temp_color.r,0.2));
                    color.xyz *= max(0.0, fractal(world_vert.xz*0.5)+0.5);
                #endif

                #if defined(MAGMA_FLOW)
                    vec2 frag_tex_coordsB = frag_tex_coords;                            //copy the variable
                    vec2 frag_tex_coordsC = frag_tex_coords;                            //copy the variable
                    frag_tex_coordsB.y -= time * 0.3;                                   //makes texture 'scroll' in the y axis
                    frag_tex_coordsC.y -= time * 0.5;

                    vec3 temp_color = texture(tex0, frag_tex_coordsB).xyz * (pow(texture(tex1, frag_tex_coordsC).a, 2.2) + 0.1);
                    color.xyz = temp_color * 2.0;
                #endif

                #if defined(VOLUME_SHADOWS)
                    fog_color *= mix(VolumeShadow(world_vert), 1.0, 0.3);
                #endif

                #if !defined(NO_VELOCITY_BUF)

                    #if defined(CHARACTER)
                        out_vel.xyz = vel;
                        out_vel.a = 1.0;
                    #elif defined(ITEM)
                        out_vel.xyz = vel * 60.0;
                        out_vel.a = 1.0;
                    #else
                        out_vel = vec4(0.0);
                    #endif

                #endif  // ^ !defined(NO_VELOCITY_BUF)

                #if defined(TAA_WRITES_MOTION)
                    // (uv this frame minus uv last frame; w: written, not from depth)
                    out_mv = vec4((taa_clip.xy / taa_clip.w - taa_prev_clip.xy / taa_prev_clip.w) * 0.5, 0.0, 1.0);
                #endif

                #if defined(FIRE_DECAL_ENABLED) && !defined(NO_DECALS)
                    color.xyz = mix(color.xyz, flame_final_color, flame_final_contrib);
                    #if defined(MIRROR_WRITES)
                        out_mirror_share.rgb *= 1.0 - clamp(flame_final_contrib, 0.0, 1.0);
                    #endif
                #endif // FIRE_DECAL_ENABLED

                #if defined(CHARACTER)
                    vec3 temp = orig_vert * 2.0;

                    int burn_int = int(blood_texel.b * 255.0);

                    if(burn_int > 0){
                        int on_fire = 0;

                        if(burn_int > 127){
                            on_fire = 1;
                        }

                        int burnt_amount = burn_int - on_fire * 128;

                        float burned = abs(fractal(temp.xz*11.0)+fractal(temp.xy*7.0)+fractal(temp.yz*5.0));
                        out_color.xyz *= mix(1.0, burned*0.3, float(burnt_amount)/127.0);

                        if(on_fire == 1){
                            float fade = 0.4;// max(0.0, (0.5 - length(temp))*8.0)* max(0.0, fractal(temp.xz*7.0)+0.3);
                            float fire = abs(fractal(temp.xz*11.0+time*3.0)+fractal(temp.xy*7.0-time*3.0)+fractal(temp.yz*5.0-time*3.0));
                            float flame_amount = max(0.0, 0.5 - (fire*0.5 / pow(fade, 2.0))) * 2.0;
                            //fade = pow(abs(fractal(temp.xz*3.0+time)+fractal(temp.xy*2.0-time)+fractal(temp.yz*3.0-time))*0.9, 4.0);
                            flame_amount += pow(max(0.0, 0.7-fire), 2.0);
                            float opac = mix(pow(1.0-abs(dot(ws_normal, -normalize(ws_vertex))), 12.0), 1.0, pow((ws_normal.y+1.0)/2.0, 20.0));
                            color.xyz = mix(color.xyz,
                                vec3(1.5 * pow(flame_amount, 0.7), 0.5 * flame_amount, 0.1 * pow(flame_amount, 2.0)),
                                opac);

                            #if !defined(NO_VELOCITY_BUF)
                                out_vel.xyz += vec3(0.0, fire, 0.0) * 10.0 * on_fire;
                            #endif  // NO_VELOCITY_BUF
                        }
                    }
                #endif

                #if defined(WATERFALL_ARENA) && !defined(CAVE)
                    haze_amount = max(haze_amount, min(1.0, length(ws_vertex) * 0.01));
                #endif

#if defined(NATURAL)
                color = NaturalHaze(UnderWater(color, ws_vertex, cam_pos), ws_vertex, spec_cubemap);
                #else
                color = mix(color, fog_color, haze_amount);
                #endif

                #if defined(SKY_ARK) && defined(WATER)
                    float fade_amount = min(1.0, length(world_vert) * 0.0005);
                    fade_amount = max(0.0, fade_amount - 0.75);
                    fade_amount *= 4.0;
                    //color.xyz = vec3(pow(fade_amount, 10.0));
                    color.xyz = mix(color.xyz, textureLod(spec_cubemap, ws_vertex, 0).xyz * vec3(1.2,1.1,1.0), min(fade_amount, 1.0));
                #endif

                #if defined(ALPHA)
                    out_color = vec4(color,colormap.a);
                #elif defined(WATER)
                    out_color = vec4(color,spec_val);
                    #if defined(RR_WRITES_GUIDES)
                        // (Overgrowth Online RT: water, mostly what it reflects)
                        out_rr_albedo = vec4(vec3(clamp(1.0 - spec_val, 0.0, 1.0)) * 0.5, 0.0);
                        out_rr_specular = vec4(vec3(clamp(spec_val, 0.0, 1.0)), 0.0);
                        out_rr_normal = vec4(normalize(ws_normal), 0.05);
                    #endif
                #else
                    out_color = vec4(color,1.0);
                #endif

                /*
                vec3 avg;

                for(int i=0; i<6; ++i){
                    avg += ambient_cube_color[i];
                }

                avg /= 6.0;
                out_color.xyz = avg;
                out_color.xyz = ambient_color;
                */

                /*
                #if defined(CHARACTER)
                    float dark_world_amount = sin(time)*0.5+0.5;
                    out_color.xyz = mix(out_color.xyz, vec3(mix(1.0,0.8, dark_world_amount) - dot(ws_normal, -normalize(ws_vertex))),dark_world_amount);
                    out_color.a = 1.0;
                #endif
                */

                #if defined(CHARACTER)
                    out_color.a = alpha;
                #endif

                #if defined(TERRAIN) && !defined(TERRAIN_NO_EDGE_FADE)
                    out_color.a *= (1.0 - terrain_edge_fade);
                    #if defined(MIRROR_WRITES)
                        out_mirror_share.rgb *= terrain_edge_fade > 0.0 ? 0.0 : 1.0;  // (blended there)
                    #endif
                #endif

                //out_color.xyz = vec3(1.0)
            #endif // DEPTH_ONLY
        #endif // PARTICLE

        /*
        #if !defined(DEPTH_ONLY) && !defined(PLANT)
            //out_color.xyz = vec3(blood_texel.b);

            #if defined(NO_REFLECTION_CAPTURE)
                out_color.xyz = vec3(0.0);
            #else
                out_color.xyz = LookUpReflectionShapes(ref_cap_cubemap, world_vert, normalize(ws_vertex), 0.0);
            #endif
        #endif
        */

        //out_color.xyz = colormap.xyz; // albedo
        //out_color.xyz = vec3(colormap.a); // metalness

    #endif  // ^ end in-scene objects section

    // Note: If you want to hack in some hard-coded setting here,
    // like:
    //
    // out_color.xyz = vec3(1.0);
    //
    // You must wrap it with:
    //
    // #if !defined(DEPTH_ONLY) && defined(YOUR_OBJECT_TYPE)
    // #endif
}
#endif  // MIRROR_PASS
