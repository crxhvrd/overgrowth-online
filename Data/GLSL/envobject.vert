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

#include "lighting150.glsl"
#if defined(PLANT) || defined(SWAYS)
    #include "weather_wind.glsl"
    uniform vec4 wind_now;   // Overgrowth Online: (Weather::SetWind)
    uniform vec4 wind_foot;  // ... where this plant stands, in its model's space, and how tall it is (Weather::Foot; #SWAYS: a tree's wood)
#endif

#if defined(WATER) && defined(NATURAL) && !defined(PARTICLE) && !defined(SIMPLE_WATER) && !defined(DEPTH_ONLY)
    #define LIVE_WATER  // Overgrowth Online: Source/Water
    #include "water_surface.glsl"
#endif

in vec3 vertex_attrib;
in vec2 tex_coord_attrib;

#if defined(DETAIL_OBJECT) && defined(PLANT)
    uniform sampler2D tex31;  // Overgrowth Online: the snow about the camera (Source/Weather/snow.h)
    uniform sampler2D tex33;  // ... and how the grass is pushed over (Source/Weather/meadow.h)
    uniform float grass_stands;  // how many of its kind there are at this time of the year (Weather::Stands)
    uniform vec2 grass_winter;   // Weather::Air::look; how much snow lies in the open, 0 .. 1
    uniform sampler2D tex32;     // the snow, coarse and wide (SnowGround::kFarPlace): z how much of it comes down there
    uniform vec4 grass_meadow;  // 1 / that map's size, where it is (x, z), 1 if any grass is
    uniform vec4 snow_grass;  // 1 / its map's size, how much of the land it covers, the eye (x, z)
#endif

#if defined(PARTICLE)
    #ifndef INSTANCED
        in vec3 normal_attrib;
        in vec3 tangent_attrib;
    #endif
#elif defined(DETAIL_OBJECT)
    in vec3 tangent_attrib;
    in vec3 bitangent_attrib;
    in vec3 normal_attrib;
    #ifdef PLANT
        in vec2 blade_root_attrib;  // (where this blade stands in the mesh: 0 but for a patch of many as one mesh)
    #endif
#elif defined(TERRAIN)
    #if defined(SNOW_SHELL)
        // Overgrowth Online: the snow about the camera as a layer of its own (Source/Weather/snow.h): vertex_attrib is a place of its mesh
        #include "weather_snow_map.glsl"
        #include "water_ice_snow.glsl"
        uniform vec4 snow_shell;  // where the mesh begins (x, z), a square's size, half of its width
        uniform vec4 snow_shape;  // the eye (x, z), how deep the snow lies, 1 / the map's size
        uniform float snow_land;  // 1 / the land's width
        uniform vec4 snow_lake;   // (Water::Shore: where the map of the water begins, 1 / its size, below 0: there is none)
        uniform sampler2D tex34;
        out float snow_ice;       // 1: it lies on a lake's ice
        out float snow_over;      // how high it is over the land
        out float snow_out;       // above 0: the other mesh's place (one fine and near, #SNOW_FAR one coarse around it)
        #if defined(SNOW_FAR)
            uniform sampler2D tex32;
        #endif
    #elif defined(ROUGH_SHELL)
        // Overgrowth Online: the ground's finer relief about the camera (Source/Weather/rough.h): vertex_attrib is a place of its mesh
        #include "weather_rough.glsl"
        uniform vec4 rough_at;     // (the map)
        uniform vec4 rough_shell;  // where the mesh begins (x, z), a square's size, 1: the coarser one round the other
        uniform float rough_land;  // 1 / the land's width
        out float rough_high;      // how high it is over the land
        out float rough_out;       // above 0: the other mesh's place
    #elif defined(SAND_SHELL)
        #include "weather_rough.glsl"
        uniform vec4 rough_at;
        // Overgrowth Online: the sand where it is pressed in (Source/Weather/sand.h): vertex_attrib is a corner of one of its tiles, y which
        uniform sampler2D tex40;       // x how far it is pressed in, metres; y the land's height
        uniform vec4 sand_shell;       // the map's middle, 1 / its size, how far it goes
        uniform vec2 sand_land;        // 1 / the land's width, a place's size
        uniform vec4 sand_tiles[64];   // where each begins
        out float sand_down;           // how far under the land it is
    #else
    in vec3 tangent_attrib;
    in vec2 detail_tex_coord;
    #endif
#elif defined(ITEM)
    in vec3 normal_attrib;
#elif defined(SKY)
#elif defined(CHARACTER)
    #ifdef TANGENT
        in vec3 tangent_attrib;
        in vec3 bitangent_attrib;
        in vec3 normal_attrib;
    #endif

    in vec2 morph_tex_offset_attrib;
    in vec2 fur_tex_coord_attrib;

    #if defined(FUR_SHELL)
        #define FUR_VERTEX
        #include "fur.glsl"
        invariant gl_Position;
    #endif

    #if defined(GPU_SKINNING)

        in vec4 bone_weights;
        in vec4 bone_ids;
        in vec3 morph_offsets;

    #else  // GPU_SKINNING

        in vec4 transform_mat_column_a;
        in vec4 transform_mat_column_b;
        in vec4 transform_mat_column_c;

    #endif  // GPU_SKINNING

    in vec3 vel_attrib;
#else // static object

    in vec3 model_translation_attrib;  // set per-instance. separate from rest because it's not needed in the fragment shader, so is not slow on low-end GPUs

    #if defined(ATTRIB_ENVOBJ_INSTANCING)
        in vec3 model_scale_attrib;
        in vec4 model_rotation_quat_attrib;
        in vec4 color_tint_attrib;
        in vec4 detail_scale_attrib;
    #endif

    #ifdef TANGENT
        in vec3 tangent_attrib;
        in vec3 bitangent_attrib;
        in vec3 normal_attrib;
    #endif

    #ifdef PLANT
        in vec3 plant_stability_attrib;
    #endif
#endif

#if defined(GPU_PARTICLE_FIELD)
    uniform mat4 mvp;
    uniform mat4 projection_matrix;
    uniform mat4 view_matrix;
    uniform vec3 cam_pos;
    uniform float time;
    uniform vec2 viewport_dims;
    uniform vec3 cam_dir;
    uniform float time_scale;
#elif defined(PARTICLE)
    uniform mat4 mvp;
    const int kMaxInstances = 100;

    #ifdef INSTANCED
        uniform InstanceInfo {
            vec4 instance_color[kMaxInstances];
            mat4 instance_transform[kMaxInstances];
        };
    #endif
#elif defined(DETAIL_OBJECT)
    uniform vec3 cam_pos;
    uniform vec3 ws_light;
    uniform float time;

    #if defined(UBO_BATCH_SIZE_8X)
        const int kMaxInstances = 200 * 8;
    #elif defined(UBO_BATCH_SIZE_4X)
        const int kMaxInstances = 200 * 4;
    #elif defined(UBO_BATCH_SIZE_2X)
        const int kMaxInstances = 200 * 2;
    #else
        const int kMaxInstances = 200 * 1;  // 200 * 4 * 4 * 5 < 16384 , which is lowest possible support uniform block size
    #endif

    uniform InstanceInfo {
        mat4 transforms[kMaxInstances];
        vec4 texcoords2[kMaxInstances];
    };

    uniform float height;
    uniform float max_distance;
    uniform float near_distance;  // (Overgrowth Online: plants thin out past it, drawn wider)
    uniform float grass_patch;  // (1: many blades in one mesh, blade_root_attrib)
    uniform mat4 shadow_matrix[4];
    uniform mat4 projection_view_mat;
#elif defined(ITEM)
    uniform mat4 projection_view_mat;
    uniform mat4 model_mat;
    uniform mat4 old_vel_mat;
    uniform mat4 new_vel_mat;
    uniform vec3 cam_pos;
    uniform mat4 shadow_matrix[4];
#elif defined(TERRAIN)
    uniform vec3 cam_pos;
    uniform mat4 projection_view_mat;
    uniform vec3 ws_light;
    uniform mat4 shadow_matrix[4];
#elif defined(CHARACTER)
    #ifndef DEPTH_ONLY
        uniform vec3 cam_pos;
        uniform mat4 shadow_matrix[4];
    #endif

    uniform mat4 mvp;

    #if defined(GPU_SKINNING)
        // The bones, 4 texels each from bone_base (Overgrowth Online: the frame ring
        // as a buffer texture; a uniform array indexed per vertex serializes)
        uniform samplerBuffer tex20;
        uniform int bone_base;
        #if !defined(DEPTH_ONLY)
            uniform int touch_base;  // the snow each bone touched (Source/Weather/onbody.h)
        #endif

        mat4 BoneMat(float id) {
            int at = bone_base + int(id) * 4;
            return mat4(texelFetch(tex20, at), texelFetch(tex20, at + 1), texelFetch(tex20, at + 2), texelFetch(tex20, at + 3));
        }

        #if defined(TEMPORAL_MV) && !defined(DEPTH_ONLY)
            // Overgrowth Online (TAA): last frame's bones, the same way from prev_bone_base
            uniform int prev_bone_base;

            mat4 PrevBoneMat(float id) {
                int at = prev_bone_base + int(id) * 4;
                return mat4(texelFetch(tex20, at), texelFetch(tex20, at + 1), texelFetch(tex20, at + 2), texelFetch(tex20, at + 3));
            }
        #endif
    #endif  // GPU_SKINNING
#elif defined(SKY)
    uniform mat4 projection_view_mat;
    uniform vec3 cam_pos;
#else // static object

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

    vec3 GetInstancedModelScale(int instance_id) {
        #if defined(ATTRIB_ENVOBJ_INSTANCING)
            return model_scale_attrib;
        #else
            return instances[instance_id].model_scale;
        #endif
    }

    vec4 GetInstancedModelRotationQuat(int instance_id) {
        #if defined(ATTRIB_ENVOBJ_INSTANCING)
            return model_rotation_quat_attrib;
        #else
            return instances[instance_id].model_rotation_quat;
        #endif
    }

    vec4 GetInstancedColorTint(int instance_id) {
        #if defined(ATTRIB_ENVOBJ_INSTANCING)
            return color_tint_attrib;
        #else
            return instances[instance_id].color_tint;
        #endif
    }

    #if defined(DETAILMAP4)
        vec4 GetInstancedDetailScale(int instance_id) {
            #if defined(ATTRIB_ENVOBJ_INSTANCING)
                return detail_scale_attrib;
            #else
                return instances[instance_id].detail_scale;
            #endif
        }
    #endif

    uniform mat4 projection_view_mat;
    uniform vec3 cam_pos;
    uniform mat4 shadow_matrix[4];
    uniform float time;
#endif


#ifdef SHADOW_CASCADE
    //#define frag_tex_coords geom_tex_coords
    //#define world_vert      geom_world_vert

    #ifdef CHARACTER
        //#define fur_tex_coord   geom_fur_tex_coord
    #endif  // CHARACTER

#endif  // SHADOW_CASCADE

#if !defined(SHADOW_CASCADE)
    // Overgrowth Online: the depth prepass and the colour pass are programs of their own: without this each may round the wind's sums its
    // own way, and where a blade was then a hair behind its own depth, neither it nor the ground was drawn: the sky's white (user 12-22)
    invariant gl_Position;
#endif

out vec3 world_vert;

// Overgrowth Online (TAA): the motion of what moves, this frame's clip position and
// last frame's, both through the cameras without the jitter (Temporal::ViewProj)
#if defined(TEMPORAL_MV) && !defined(DEPTH_ONLY) && (defined(CHARACTER) || defined(ITEM) || defined(DETAIL_OBJECT))
    uniform mat4 taa_view_proj;
    uniform mat4 taa_prev_view_proj;
    #if defined(ITEM)
        uniform mat4 taa_prev_model_mat;
    #elif defined(DETAIL_OBJECT)
        uniform vec4 wind_was;   // (last frame's wind_now and time: Weather::SetWindBefore)
        uniform float time_was;
    #endif

    out vec4 taa_clip;
    out vec4 taa_prev_clip;
#endif

#if defined(PARTICLE)
    out vec2 tex_coord;

    #if defined(NORMAL_MAP_TRANSLUCENT) || defined(WATER) || defined(SPLAT)
        out vec3 tangent_to_world1;
        out vec3 tangent_to_world2;
        out vec3 tangent_to_world3;
    #endif

    flat out int instance_id;
#elif defined(GPU_PARTICLE_FIELD)
    out vec2 tex_coord;
    out float alpha;
    flat out int instance_id;
#elif defined(DETAIL_OBJECT)
    out vec2 frag_tex_coords;
    out vec2 base_tex_coord;
    out mat3 tangent_to_world;
    out float grass_tip;  // (0 at the ground, 1 at its height: a patch of many blades so, other plants as -1 to -2)
    out vec4 grass_foot;  // (clip space: the ground straight below; w 0: no plant)
    out vec4 grass_sun;   // (clip space: where the sun's ray through here meets the ground; w 0: none, the sun is too low)
    out vec4 grass_clip;
    out float grass_over;  // (metres over the ground)
    out float grass_dissolve;  // (Overgrowth Online: plants fade out in place, see below)

    #define TERRAIN_LIGHT_OFFSET vec2(0.0);//vec2(0.0005)+ws_light.xz*0.0005
#elif defined(ITEM)
    #ifndef DEPTH_ONLY
        #ifndef NO_VELOCITY_BUF
            out vec3 vel;
        #endif

        #ifdef TANGENT
            out vec3 frag_normal;
        #endif
    #endif

    out vec2 frag_tex_coords;
#elif defined(SKY)
#elif defined(TERRAIN)
    #if defined(DETAILMAP4)
        out vec3 frag_tangent;
    #endif

    #if !defined(SIMPLE_SHADOW)
        //out float alpha;
    #endif

    out vec4 frag_tex_coords;

    const float terrain_size = 500.0;
    const float fade_distance = 50.0;
    const float fade_mult = 1.0 / fade_distance;

    #define TERRAIN_LIGHT_OFFSET vec2(0.0);//vec2(0.0005)+ws_light.xz*0.0005
#elif defined(CHARACTER)
    out vec2 fur_tex_coord;

    #ifdef TANGENT
        out mat3 tan_to_obj;
    #endif

    #ifndef DEPTH_ONLY
        out vec3 concat_bone1;
        out vec3 concat_bone2;
        out vec2 tex_coord;
        out vec2 morphed_tex_coord;
        out vec3 orig_vert;
        out vec4 body_touch;
        out float body_wash;
        out vec4 body_sanded;  // (weather_body.glsl)
        out vec4 body_muddied;

        #ifndef NO_VELOCITY_BUF
            out vec3 vel;
        #endif
    #endif
#else // static object

    #if defined(ATTRIB_ENVOBJ_INSTANCING)
        flat out vec3 model_scale_frag;
        flat out vec4 model_rotation_quat_frag;
        flat out vec4 color_tint_frag;

        #if defined(DETAILMAP4)
            flat out vec4 detail_scale_frag;
        #endif
    #endif

    #ifdef TANGENT
        out mat3 tan_to_obj;
    #endif

    out vec2 frag_tex_coords;

    #ifndef NO_INSTANCE_ID
        flat out int instance_id;
    #endif
#endif

// Overgrowth Online: near and far versions of a tree, and small things far off, dissolve into each other
// (EnvObject::DrawLimits): how much of it is there yet (x), how much has gone (y)
#if defined(NATURAL) && !defined(SHADOW_CASCADE) && !defined(DETAIL_OBJECT) && !defined(TERRAIN) && !defined(CHARACTER) && !defined(ITEM) && !defined(SKY) && !defined(PARTICLE) && !defined(GPU_PARTICLE_FIELD) && !defined(WATER)
    #define LOD_FADE
#endif
#ifdef LOD_FADE
    uniform vec4 lod_range;  // near, far, the stretch as a share of them, what a small thing's size gives as far
    uniform vec3 lod_eye;
    flat out vec2 lod_fade;
#endif

// Overgrowth Online: a generated tree's crown (MapGen/tree_baker.cpp, crown_of; Model::ReadCrown). Farther off its clusters of leaves go
// one after the other, each in its own time, and those left grow to cover for them: as much leaf as ever, never a version that takes over from
// another. (Cook et al. 2007, "Stochastic Simplification of Aggregate Detail")
#if defined(NATURAL) && defined(PLANT) && !defined(DETAIL_OBJECT)
    #define CROWN_LOD
    out float crown_there;  // how much of this cluster's leaf is there: it goes leaf by leaf (envobject.frag). Shrinking, boughs were seen to grow as one came near, user 12-23
    uniform vec4 crown_lod;   // 1 / how many clusters it has (0: no such crown), the most of them it can show; how wide a cluster is to how wide the crown is, squared: across, up
    uniform vec4 crown_by;    // 1 / how much larger they are in this model across and up, 1 / how far in they were pulled for that
    uniform vec4 crown_box;   // its low corner, the step its clusters' middles are counted in
    uniform vec4 crown_heart;  // its middle; the least share of them that is left
    uniform vec3 crown_eye;
    vec3 CrownPoint(vec3 at, vec2 packed_cluster, float away) {
        float share = min(crown_lod.y, away > 50.0 ? max(crown_heart.w, pow(50.0 / away, 1.85)) : 1.0);
        float row = floor(packed_cluster.x / 4096.0), order = floor(packed_cluster.y / 4096.0);
        vec3 middle = crown_box.xyz + crown_box.w * vec3(packed_cluster.x - 4096.0 * row, row, packed_cluster.y - 4096.0 * order);
        float there = clamp((1.3 * share - (order + 0.5) * crown_lod.x) / (0.3 * share), 0.0, 1.0);
        there = there * there * (3.0 - 2.0 * there);
        crown_there = there * there;
        float leaf = share < 0.769 ? 1.111 * share : mix(0.8545, 1.0, (share - 0.769) / 0.231);  // (how much of its leaf that is)
        // (the larger they are the nearer the middle: the crown as wide as ever. tree_baker.cpp's grown)
        vec2 spread = crown_lod.zw, in_by = max(vec2(0.25), 1.0 - (1.0 / leaf - 1.0) * spread);
        vec2 all_by = sqrt((1.0 + spread) / (in_by + spread / leaf));
        vec2 pulled = sqrt(in_by) * all_by * crown_by.zw, large = step(0.0001, there) * all_by * crown_by.xy / sqrt(leaf);
        return crown_heart.xyz + (middle - crown_heart.xyz) * pulled.xyx + (at - middle) * large.xyx;
    }
#endif

#if defined(CARD)
    #include "tree_card.glsl"
    uniform vec4 card_place;  // its middle in the model's space, how far it goes
    uniform vec3 card_eye;
    out vec3 card_spot;
    flat out vec3 card_way;
    flat out vec4 card_mid;
    flat out vec4 card_turned;
#endif

const float water_height = 26.0;
const float refract_amount = 0.6;

void GenerateNormal() {

}

//#define GRASS_ESSENTIALS
#ifdef GRASS_ESSENTIALS
    layout (std140) uniform ClusterInfo {
        uvec3 grid_size;
        uint num_decals;
        uint num_lights;
        uint light_cluster_data_offset;
        uint light_data_offset;
        uint cluster_width;
        mat4 inv_proj_mat;
        vec4 viewport;
        float z_near;
        float z_mult;
        float pad3;
        float pad4;
    };


    #define NUM_GRID_COMPONENTS 2u
    #define ZCLUSTERFUNC(val) (log(-1.0 * (val) - z_near + 1.0) * z_mult)

    #define light_decal_data_buffer tex15
    #define cluster_buffer tex13

    const uint COUNT_BITS = 24u;
    const uint COUNT_MASK = ((1u << (32u - COUNT_BITS)) - 1u);
    const uint INDEX_MASK = ((1u << (COUNT_BITS)) - 1u);

    uniform samplerBuffer light_decal_data_buffer;
    uniform usamplerBuffer cluster_buffer;

    // this MUST match the one in source or bad things happen
    struct DecalData {
        vec3 scale;
        float spawn_time;
        vec4 rotation;  // quaternion
        vec3 position;
        float pad1;

        vec4 tint;
        vec4 uv;
        vec4 normal;
    };

    #define DECAL_SIZE_VEC4 6u

    DecalData FetchDecal(uint decal_index) {
        DecalData decal;

        vec4 temp        = texelFetch(light_decal_data_buffer, int(DECAL_SIZE_VEC4 * decal_index + 0u));
        decal.scale      = temp.xyz;
        decal.spawn_time = temp.w;
        decal.rotation   = texelFetch(light_decal_data_buffer, int(DECAL_SIZE_VEC4 * decal_index + 1u));
        decal.position   = texelFetch(light_decal_data_buffer, int(DECAL_SIZE_VEC4 * decal_index + 2u)).xyz;
        decal.pad1       = 0.0f;

        decal.tint = texelFetch(light_decal_data_buffer, int(DECAL_SIZE_VEC4 * decal_index + 3u));

        decal.uv = texelFetch(light_decal_data_buffer, int(DECAL_SIZE_VEC4 * decal_index + 4u));

        decal.normal = texelFetch(light_decal_data_buffer, int(DECAL_SIZE_VEC4 * decal_index + 5u));

        return decal;
    }

    #define decalShadow 1

    void CalculateDecals(uint decal_val, inout vec3 vert) {
        // number of decals in current cluster
        uint decal_count = (decal_val >> COUNT_BITS) & COUNT_MASK;

        //colormap.xyz = vec3(decal_count) / 16.0;
        //return;

        // debug option, uncomment to visualize clusters
        //colormap.xyz = vec3(min(decal_count, 63u) / 63.0);
        //colormap.xyz = vec3(g.z / grid_size.z);

        // index into cluster_decals
        uint first_decal_index = decal_val & INDEX_MASK;

        // decal list data is immediately after cluster lookup data
        uint num_clusters = grid_size.x * grid_size.y * grid_size.z;
        first_decal_index = first_decal_index + 2u * num_clusters;

        vec3 orig_vert = vert;

        for (uint i = 0u; i < decal_count; ++i) {
            // texelFetch takes int
            uint decal_index = texelFetch(cluster_buffer, int(first_decal_index + i)).x;

            DecalData decal = FetchDecal(decal_index);
            float spawn_time = decal.spawn_time;

            vec2 start_uv = decal.uv.xy;
            vec2 size_uv = decal.uv.zw;

            vec2 start_normal = decal.normal.xy;
            vec2 size_normal = decal.normal.zw;

            // We omit scale component because we want to keep normal unit length
            // We omit translation component because normal
            mat3 rotation_mat = mat_from_quat(decal.rotation);
            vec3 decal_ws_normal = rotation_mat * vec3(0.0, 1.0, 0.0);

            vec3 inv_scale = vec3(1.0f) / decal.scale;
            mat3 inv_rotation_mat = transpose(rotation_mat);
            vec3 temp = (inv_rotation_mat * (orig_vert - decal.position)) * inv_scale;

            if(abs(temp[0]) < 0.5 && abs(temp[1]) < 0.5 && abs(temp[2]) < 0.5){
                bool ambient_shadow = false;
                int type = int(decal.tint[3]);
                bool skip = false;
                vec3 dir;

                switch (type) {
                    case decalShadow:
                        dir = normalize(orig_vert - decal.position);
                        dir.y = -1.0;
                        dir = normalize(dir);
                        vert += dir * max(0.0, (0.8 - length(temp)*2.0))*0.2;
                        break;
                }
            }
        }
    }
#endif  // GRASS_ESSENTIALS


mat3 mat_from_quat(vec4 q) {
    float qxx = q.x * q.x;
    float qyy = q.y * q.y;
    float qzz = q.z * q.z;
    float qxz = q.x * q.z;
    float qxy = q.x * q.y;
    float qyz = q.y * q.z;
    float qwx = q.w * q.x;
    float qwy = q.w * q.y;
    float qwz = q.w * q.z;

    mat3 m;
    m[0][0] = 1.0f - 2.0f * (qyy +  qzz);
    m[0][1] = 2.0f * (qxy + qwz);
    m[0][2] = 2.0f * (qxz - qwy);

    m[1][0] = 2.0f * (qxy - qwz);
    m[1][1] = 1.0f - 2.0f * (qxx +  qzz);
    m[1][2] = 2.0f * (qyz + qwx);

    m[2][0] = 2.0f * (qxz + qwy);
    m[2][1] = 2.0f * (qyz - qwx);
    m[2][2] = 1.0f - 2.0f * (qxx +  qyy);

    return m;
}

vec3 quat_mul_vec3(vec4 q, vec3 v) {
    // Adapted from https://github.com/g-truc/glm/blob/master/glm/detail/type_quat.inl
    // Also from Fabien Giesen, according to - https://blog.molecular-matters.com/2013/05/24/a-faster-quaternion-vector-multiplication/
    vec3 quat_vector = q.xyz;
    vec3 uv = cross(quat_vector, v);
    vec3 uuv = cross(quat_vector, uv);
    return v + ((uv * q.w) + uuv) * 2;
}

vec3 transform_vec3(vec3 scale, vec4 rotation_quat, vec3 translation, vec3 value) {
    vec3 result = scale * value;
    result = quat_mul_vec3(rotation_quat, result);
    result += translation;
    return result;
}


#if defined(MIRROR_PASS)  // Overgrowth Online (mirror_pass.glsl): the whole picture
in vec2 corner;
void main() {
    gl_Position = vec4(corner, 0.5, 1.0);
}
#else
void main() {
    #if defined(PARTICLE)
        #ifdef INSTANCED
            vec3 transformed_vertex = (instance_transform[gl_InstanceID] * vec4(vertex_attrib, 1.0)).xyz;

            #if defined(NORMAL_MAP_TRANSLUCENT) || defined(WATER) || defined(SPLAT)
                tangent_to_world3 = normalize((instance_transform[gl_InstanceID] * vec4(0,0,-1,0)).xyz);
                tangent_to_world1 = normalize((instance_transform[gl_InstanceID] * vec4(1,0,0,0)).xyz);
                tangent_to_world2 = normalize(cross(tangent_to_world1,tangent_to_world3));
            #endif
        #else
            vec3 transformed_vertex = vertex_attrib;

            #if defined(NORMAL_MAP_TRANSLUCENT) || defined(WATER) || defined(SPLAT)
                tangent_to_world3 = normalize(normal_attrib * -1.0);
                tangent_to_world1 = normalize(tangent_attrib);
                tangent_to_world2 = normalize(cross(tangent_to_world1,tangent_to_world3));
            #endif
        #endif

        mat4 projection_view_mat = mvp;
        tex_coord = tex_coord_attrib;
        tex_coord[1] = 1.0 - tex_coord[1];

        #ifdef INSTANCED
            instance_id = gl_InstanceID;
        #endif
    #elif defined(GPU_PARTICLE_FIELD)
        // (Overgrowth Online: of a million only the flakes with a size are sent, KEEP of every OF, each the one it was before.
        // particles.cpp FieldShare has the same numbers: change both)
        #if defined(ASH) || defined(SANDSTORM)
            const int KEEP = 16, OF = 83;
        #elif defined(RAIN) && defined(HEAVEN_MIASMA)
            const int KEEP = 1, OF = 83;
        #elif defined(RAIN) && defined(MED)
            const int KEEP = 8, OF = 83;
        #elif defined(RAIN) && defined(LOW)
            const int KEEP = 3, OF = 83;
        #elif defined(RAIN)
            const int KEEP = 1, OF = 1;
        #elif defined(SNOW) && defined(MED)
            const int KEEP = 11, OF = 83;  // (the eleventh: puffs metres wide, together a faint mist)
        #elif defined(SNOW)
            const int KEEP = 1, OF = 1;
        #elif defined(BUGS) && defined(FIREFLY)
            const int KEEP = 1, OF = 8;
        #elif defined(BUGS) && defined(MOREBUGS)
            const int KEEP = 1, OF = 4;
        #elif defined(BUGS)
            const int KEEP = 1, OF = 10;
        #else
            const int KEEP = 1, OF = 1;
        #endif
        int flake = gl_InstanceID*1000 + (gl_VertexID/4);
        instance_id = flake/KEEP*OF + flake%KEEP;
        float speed = 0.0;
        float fall_speed = 0.0;
        float size = 0.005 * (sin(instance_id*1.327)*0.5+1.0);
        float max_dist = 16.13;

        #ifdef ASH

            int type = instance_id % 83;

            if(type == 0){
                max_dist *= 2.0;
                size *= 4.0;
                fall_speed = -2.0;
                speed = 0.3;
            } else if(type >= 1 && type < 3){
                max_dist *= 2.0;
                size *= 4.0;
                fall_speed = 1.0;
                speed = 0.2;
            } else {
                fall_speed = -0.5;
                speed = 0.1;
                size *= 80.0;
            }

        #elif defined(SANDSTORM)

            int type = instance_id % 83;

            if(type >= 0 && type < 3){
                max_dist *= 2.0;
                size *= 2.0;
                fall_speed = 1.0;
                speed = 0.2;
            } else { // cloud
                fall_speed = 0;
                speed = 0.1;
                size *= 80.0;
            }

        #elif defined(RAIN)

            speed = 0.0;
            fall_speed = 9.0;
            //max_dist *= 0.25;
            int type = instance_id % 83;

            #if defined(HEAVEN_MIASMA)
                size *= 80.0;

                if(type > 0){
                    size = 0.0;
                }
            #elif defined(MED)
                size *= 1.25;

                if(type > 7){
                    size = 0.0;
                }
            #elif defined(LOW)
                size *= 1.25;

                if(type > 2){
                    size = 0.0;
                }
            #endif

        #elif defined(SNOW)

            speed = 0.1;
            fall_speed = 1.0;

            #ifdef MED
                int type = instance_id % 83;

                if(type == 10){
                    size *= 80.0;
                }

                if(type > 10){
                    size = 0.0;
                }

                fall_speed *= 0.5;
            #endif

        #elif defined(BUGS)

            speed = 0.2;
            fall_speed = 0.0;
            size *= 0.5;
            max_dist *= 1.0;

            #ifdef FIREFLY
                max_dist *= 4.0;
                speed *= 0.5;

                if(instance_id % 8 != 0){
                    size = 0.0;
                }
            #elif defined(MOREBUGS)
                if(instance_id % 4 != 0){
                    size = 0.0;
                }
            #else
                if(instance_id % 10 != 0){
                    size = 0.0;
                }
            #endif

        #endif

        mat4 projection_view_mat = mvp;
        vec3 pos = vec3(instance_id%100, (instance_id/100)%100, instance_id/100/100);
        pos += vec3(-50, 0, -50);
        pos *= (8,4,8);
        vec3 offset = vec3(sin(instance_id*1.1), sin(instance_id*1.3), sin(instance_id*1.7)) * 5.0;
        pos += offset;
        float dist = distance(pos, cam_pos);
        pos.y -= time*speed*3.0;

        #ifdef BUGS
            pos *= 3.0;
        #endif

        pos.x += sin(time*1.7*speed+pos.x)+sin(time*speed*1.3+pos.z)+sin(time*speed*2.1+pos.y);
        pos.y += sin(time*1.1*speed+pos.x)+sin(time*speed*1.9+pos.z)+sin(time*speed*1.4+pos.y);
        pos.z += sin(time*0.7*speed+pos.x)+sin(time*speed*2.3+pos.z)+sin(time*speed*1.2+pos.y);

        #ifdef BUGS
            pos /= 3.0;
        #endif

        pos.y += time*speed*3.0;
        pos.y -= time*fall_speed;
        pos.x += sin(instance_id);

        #ifdef SANDSTORM
            pos.x -= time*15.;
        #endif

        pos += vec3(1000);

        for(int i=0; i<3; ++i){
            if(abs(pos[i] - cam_pos[i]) > max_dist){
                pos[i] -= cam_pos[i];
                pos[i] /= max_dist * 2.0;
                pos[i] = fract(pos[i]);
                pos[i] *= max_dist * 2.0;
                pos[i] -= max_dist;
                pos[i] += cam_pos[i];
            }
        }

        #if defined(SNOW) && !defined(MED)
            if(pos.y < -4.1){
                size = max(0.0, size*(1.0 + (pos.y+4.1)*3.0));
                pos.y = -4.1;
            }
        #endif

        #if defined(FIREFLY) && defined(WATER_DELETE)
            if(pos.y < 82.7){
                size = 0.0;
            }
        #endif

        dist = distance(pos, cam_pos);

        #ifdef ASH

            if(type == 0){
                float max_spark_dist = 16.0;

                if(dist > max_spark_dist){
                    size = 0.0;
                }
                alpha = (1.0 - dist/max_spark_dist)*4.0;
            } else if(type >= 1 && type < 3){
                alpha = 4.0;
            } else {
                alpha = 0.04;

                if(dist > 16){
                    size = 0.0;
                }
            }

            if(type > 15){
                size = 0.0;
            }

        #elif defined(SANDSTORM)

            if(type == 0){
                float max_spark_dist = 16.0;

                if(dist > max_spark_dist){
                    size = 0.0;
                }

                alpha = (1.0 - dist/max_spark_dist)*4.0;
            } else if(type >= 1 && type < 3){
                alpha = 4.0;
            } else {
                alpha = 0.04;

                if(dist > 16){
                    size = 0.0;
                }
            }

            if(type > 15){
                size = 0.0;
            }

        #elif defined(RAIN)

            float rain_stretch = max(1.0, 20.0 * time_scale);
            float size_mult = max(1.0, dist*0.5 - 1.0);
            size *= size_mult;
            alpha = min(0.2, 0.07/pow(size_mult,1.6)*20.0/rain_stretch)*3.0;

        #elif defined(FIREFLY)

            float size_mult = max(1.0, dist*0.7 - 1.0);
            size *= size_mult;
            alpha = 1.0/pow(size_mult, 1.5);

        #elif defined(BUGS)

            float size_mult = max(1.0, dist*0.7 - 1.0);
            size *= size_mult;
            alpha = 1.0/size_mult/size_mult;

        #else

            float size_mult = max(1.0, dist*0.5 - 1.0);
            size *= size_mult;
            alpha = 1.0/size_mult/size_mult;

            #if defined(SNOW) && defined(MED)
                //alpha *= 0.2;

                if(type == 10){
                    // (Overgrowth Online: the farther, the wider they are, and the fainter: envobject.frag has them gone at 16 m. Nearly all
                    // of this field's time went there. So of the far ones only some, each as dense as those it stands for)
                    float share = mix(1.0, 0.12, smoothstep(3.0, 11.0, dist));
                    float which = fract(float(instance_id / 83) * 0.61803399);
                    float blur = max(0.0001, 0.5 * share * (1.0 - share));  // (they come and go softly; `share` of them on the whole)
                    float stays = clamp((share - which) / blur + 0.5, 0.0, 1.0);
                    alpha = 0.001 * stays / share;

                    if(stays <= 0.0 || dist > 16.0 + size * 1.5){
                        size = 0.0;
                    }
                }
            #endif

        #endif

        tex_coord = tex_coord_attrib;

        #ifdef RAIN
            vec3 transformed_vertex = size*(inverse(view_matrix) * vec4(vertex_attrib, 0.0)).xyz * vec3(1,rain_stretch,1) + pos;
        #else
            vec3 transformed_vertex = size*(inverse(view_matrix) * vec4(vertex_attrib, 0.0)).xyz + pos;
        #endif

    #elif defined(SKY)

        vec3 transformed_vertex = cam_pos + vertex_attrib * 10000;

    #elif defined(DETAIL_OBJECT)

        mat4 obj2world = transforms[gl_InstanceID];
        vec3 transformed_vertex = (obj2world*vec4(vertex_attrib, 1.0)).xyz;

        #ifdef PLANT
            float plant_shake = 0.0;
            vec3 vertex_offset = CalcVertexOffset(transformed_vertex, vertex_attrib.y*2.0, time, plant_shake);
            vertex_offset.y *= 0.2;
            vec3 blade_foot = (obj2world * vec4(blade_root_attrib.x, 0.0, blade_root_attrib.y, 1.0)).xyz;

            #ifdef LESS_PLANT_MOVEMENT
                vertex_offset *= 0.1;
            #endif
        #endif

        mat3 obj2worldmat3 = mat3(normalize(obj2world[0].xyz),
                                  normalize(obj2world[1].xyz),
                                  normalize(obj2world[2].xyz));
        mat3 tan_to_obj = mat3(tangent_attrib, bitangent_attrib, normal_attrib);
        tangent_to_world = obj2worldmat3 * tan_to_obj;


        vec4 aux = texcoords2[gl_InstanceID];

        float embed = aux.z;
        float height_scale = aux.a;
        #ifdef PLANT
            // Overgrowth Online: grass never sinks or grows with distance (user 12-16): it
            // dissolves in place (the fragment shader's screen-door), over the last 20% before
            // max_distance and, a blade the engine is thinning away, by its own amount (sent as
            // a negative embedding). Past near_distance the blades left are drawn up to 2x wider
            {
                vec3 blade_root = obj2world[3].xyz;
                grass_tip = clamp(vertex_attrib.y / max(height, 0.0001), 0.0, 1.0);
                grass_tip = grass_patch > 0.5 ? grass_tip : -1.0 - grass_tip;
                float cam_dist = length(blade_root - cam_pos);
                float going = clamp(max(smoothstep(0.8, 1.0, cam_dist / max_distance), -min(embed, 0.0)), 0.0, 1.0);
                // (a card loses its blades one by one, each card others: the fragment shader's; before it, which card's)
                grass_dissolve = 0.25 + going + 2.0 * floor(31.99 * WindHash(ivec2(floor(blade_root.xz * 16.0))));
                if(near_distance > 0.0) {
                    float widen = 1.0;  // (cards keep their size: one that grew as one walked off it was seen to, user 12-21)
                    if(grass_patch > 0.5) {
                        // (thin blades, not cards: as much wider as fewer are left, (near / d)^2)
                        widen = clamp(cam_dist * cam_dist / (near_distance * near_distance), 1.0, 4.0);
                        // (real blades: each narrows away in its own time)
                        // (gone at once below a quarter: a sliver under a pixel gets no sure colour)
                        float mine = clamp((1.0 - going) * 4.0 - 3.0 * WindHash(ivec2(floor(blade_foot.xz * 53.0))), 0.0, 1.0);
                        widen *= mine < 0.25 ? 0.0 : mine;
                        grass_dissolve = 0.25;
                    }
                    transformed_vertex.xz = blade_foot.xz + (transformed_vertex.xz - blade_foot.xz) * widen;
                }
                transformed_vertex.y -= max(embed, 0.0)*height*height_scale;
            }
        #else
            grass_dissolve = 0.25;
            grass_tip = -1.0;
            grass_foot = grass_sun = vec4(0.0);
            grass_over = 0.0;
            transformed_vertex.y -= max(embed, max(0.0, length(transformed_vertex.xyz - cam_pos) / max_distance - 0.6) * 2.5) * height * height_scale;  // (DetailObjectSurface::SinkAt)
        #endif

        #ifdef PLANT
            transformed_vertex += (obj2world * vec4(vertex_offset,0.0)).xyz;
            // Overgrowth Online: each blade bows over its own length, by the wind and by what goes through it (Source/Weather/meadow.h)
            // (in winter a third of the tufts are gone, and the rest shorter; and the deeper the snow, the more of them is under it, user
            // 12-23: Weather::BladeLeft)
            float blade_left = 1.0;
            if (grass_winter.x > 0.0) {
                blade_left = (1.0 - 0.25 * grass_winter.x) * step(0.35 * grass_winter.x, WindHash(ivec2(floor(blade_foot.xz * 7.0))));
            }
            if (grass_stands < 1.0) {  // (flowers, seed heads, ferns: they come and go one after the other)
                blade_left *= clamp((grass_stands - WindHash(ivec2(floor(blade_foot.xz * 11.0)))) * 6.0, 0.0, 1.0);
            }
            if (grass_winter.y > 0.0) {
                blade_left *= 1.0 - smoothstep(0.20, 0.62, grass_winter.y * textureLod(tex32, blade_foot.xz / 256.0, 0.0).z);
            }
            transformed_vertex = blade_foot + (transformed_vertex - blade_foot) * blade_left;
            float blade_up = blade_left * max(0.0, vertex_attrib.y) * length(obj2world[1].xyz), blade_tip = clamp(vertex_attrib.y / max(height, 0.0001), 0.0, 1.0);
            vec4 blade_pushed = vec4(0.0);
            if (grass_meadow.w > 0.0) {
                vec2 off = abs(blade_foot.xz - grass_meadow.yz);
                blade_pushed = textureLod(tex33, blade_foot.xz * grass_meadow.x, 0.0) * smoothstep(22.0, 19.0, max(off.x, off.y));
            }
            float blade_free = 1.0 - 0.55 * snow_grass.y;  // (snow makes it stiff)
            vec2 blade_load = vec2(0.0);
            if (snow_grass.y > 0.0) {
                // (its load bows each tuft over, its own way and as far as it holds; where somebody went through that it lies flat)
                float pressed = clamp(textureLod(tex31, blade_foot.xz * snow_grass.x, 0.0).x, 0.0, 1.0) * (1.0 - smoothstep(14.0, 18.0, distance(blade_foot.xz, snow_grass.zw)));
                float tuft = WindHash(ivec2(floor(blade_foot.xz * 5.0))), turn = 6.2832 * WindNoise(blade_foot.xz * 0.6 + 3.0) + 2.0 * tuft;
                blade_load = vec2(cos(turn), sin(turn)) * mix(snow_grass.y * (0.55 + 0.60 * tuft), 1.45, pressed);
            }
            vec2 blade_wind = WindBlade(blade_foot, blade_tip, wind_now, time) * blade_free;
            vec3 blade_bend = BladeBend(BladeBoth(blade_pushed.xy, blade_wind + blade_load), blade_up, blade_tip);
            transformed_vertex += blade_bend;
            {
                // (it stands on a plane, its patch's: what shades it there shades it here, so its light is looked up on the ground)
                vec3 ground_up = normalize(obj2world[1].xyz);
                float over = max(0.0, dot(transformed_vertex - blade_foot, ground_up)), sun_up = dot(ws_light, ground_up);
                grass_over = over;
                grass_foot = projection_view_mat * vec4(transformed_vertex - ground_up * over, 1.0);
                grass_sun = sun_up > 0.12 ? projection_view_mat * vec4(transformed_vertex - ws_light * (over / sun_up), 1.0) : vec4(0.0);
            }
        #endif

        vec3 temp = transformed_vertex.xyz;
        transformed_vertex.xyz = temp;

        frag_tex_coords = tex_coord_attrib;
        base_tex_coord = aux.xy+TERRAIN_LIGHT_OFFSET;

        frag_tex_coords[1] = 1.0 - frag_tex_coords[1];
        base_tex_coord[1] = 1.0 - base_tex_coord[1];

    #elif defined(ITEM)

        vec3 transformed_vertex = (model_mat * vec4(vertex_attrib, 1.0)).xyz;

        frag_tex_coords = tex_coord_attrib;
        frag_tex_coords[1] = 1.0 - frag_tex_coords[1];

        #ifndef DEPTH_ONLY
            #ifndef NO_VELOCITY_BUF
                vec4 old_vel = old_vel_mat * vec4(vertex_attrib, 1.0);
                vec4 new_vel = new_vel_mat * vec4(vertex_attrib, 1.0);
                vel = (new_vel - old_vel).xyz;
            #endif

            #ifdef TANGENT
                frag_normal = normal_attrib;
            #endif
        #endif

    #elif defined(TERRAIN)

        #if defined(SNOW_SHELL)
            vec2 snow_at = snow_shell.xy + vertex_attrib.xz * snow_shell.z;
            float snow_away = distance(snow_at, snow_shape.xy);
            #if defined(SNOW_FAR)
                vec4 snow_here = textureLod(tex32, snow_at * snow_shape.w, 0.0);
                snow_out = 12.1 - snow_away;
                // (thinner toward its edge, a hundred metres off: past it the snow is only the land's colour)
                float snow_near = 1.0 - smoothstep(0.62, 0.97, snow_away / snow_shell.w);
            #else
                vec4 snow_here = SnowMap(snow_at, snow_shape.w);
                snow_out = snow_away - 12.3;
                const float snow_near = 1.0;
            #endif
            snow_over = snow_here.y < -900.0 ? -1000.0 : snow_here.z * snow_shape.z * (1.0 - snow_here.x * 0.90) * snow_near;
            // (on ice thin snow gives way to the ice itself, in patches. As on land it was drawn as what is under it: a frozen lake
            // was brown earth with puddles till the last of the snow was gone)
            vec4 lake_here = snow_lake.z >= 0.0 ? textureLod(tex34, (snow_at - snow_lake.x) * snow_lake.y, 0.0) : vec4(-1000.0);
            snow_ice = smoothstep(-0.4, 0.4, lake_here.y) * smoothstep(-0.15, -0.05, snow_here.y - lake_here.x);
            snow_over -= snow_ice * IceSnowThins(snow_at);
            vec3 transformed_vertex = vec3(snow_at.x, snow_here.y + max(0.0, snow_over), snow_at.y);
            vec3 tangent_attrib = vec3(1.0, 0.0, 0.0);
            vec2 tex_coord_attrib = snow_at * snow_land + 0.5, detail_tex_coord = snow_at;
        #elif defined(ROUGH_SHELL)
            vec2 rough_xz = rough_shell.xy + vertex_attrib.xz * rough_shell.z;
            vec4 rough_here = RoughMap(rough_xz, rough_at);
            float rough_away = distance(rough_xz, cam_pos.xz);
            rough_high = rough_here.x < -900.0 ? -1000.0 : rough_here.y * RoughSeen(rough_xz, cam_pos.xz, rough_at);
            rough_out = rough_shell.w > 0.5 ? 11.5 - rough_away : rough_away - 11.7;
            vec3 transformed_vertex = vec3(rough_xz.x, rough_here.x + max(0.0, rough_high), rough_xz.y);
            vec3 tangent_attrib = vec3(1.0, 0.0, 0.0);
            vec2 tex_coord_attrib = rough_xz * rough_land + 0.5, detail_tex_coord = rough_xz;
        #elif defined(SAND_SHELL)
            // (a corner: between four places of the map)
            vec2 sand_at = sand_tiles[int(vertex_attrib.y)].xy + vertex_attrib.xz * sand_land.y, sand_off = abs(sand_at - sand_shell.xy);
            vec4 sand_here = textureLod(tex40, sand_at * sand_shell.z, 0.0);
            sand_down = sand_here.x * smoothstep(sand_shell.w, sand_shell.w - 2.5, max(sand_off.x, sand_off.y));
            float sand_seen = RoughSeen(sand_at, cam_pos.xz, rough_at);
            if (sand_seen > 0.0) {
                sand_down -= sand_seen * RoughMap(sand_at, rough_at).y;
            }
            vec3 transformed_vertex = vec3(sand_at.x, sand_here.y - sand_down, sand_at.y);
            vec3 tangent_attrib = vec3(1.0, 0.0, 0.0);
            vec2 tex_coord_attrib = sand_at * sand_land.x + 0.5, detail_tex_coord = sand_at;
        #else
            vec3 transformed_vertex = vertex_attrib;
        #endif

        #if defined(DETAILMAP4)
            frag_tangent = tangent_attrib;
        #endif

        #if !defined(SIMPLE_SHADOW)
            //alpha = min(1.0,(terrain_size-vertex_attrib.x)*fade_mult)*
            //    min(1.0,(vertex_attrib.x+500.0)*fade_mult)*
            //    min(1.0,(terrain_size-vertex_attrib.z)*fade_mult)*
            //    min(1.0,(vertex_attrib.z+500.0)*fade_mult);
            //alpha = max(0.0,alpha);
        #endif

        frag_tex_coords.xy = tex_coord_attrib+TERRAIN_LIGHT_OFFSET;
        frag_tex_coords.zw = detail_tex_coord*0.1;
        frag_tex_coords[1] = 1.0 - frag_tex_coords[1];
        frag_tex_coords[3] = 1.0 - frag_tex_coords[3];

    #elif defined(CHARACTER)

        #if defined(GPU_SKINNING)

            mat4 concat_bone = BoneMat(bone_ids[0]);
            concat_bone *= bone_weights[0];

            for (int i = 1; i < 4; i++) {
                concat_bone += bone_weights[i] * BoneMat(bone_ids[i]);
            }

            vec3 offset = (concat_bone * vec4(morph_offsets, 0.0)).xyz;
            concat_bone[3] += vec4(offset, 0.0);

        #else  // GPU_SKINNING

            mat4 concat_bone;
            concat_bone[0] = vec4(transform_mat_column_a[0], transform_mat_column_b[0], transform_mat_column_c[0], 0.0);
            concat_bone[1] = vec4(transform_mat_column_a[1], transform_mat_column_b[1], transform_mat_column_c[1], 0.0);
            concat_bone[2] = vec4(transform_mat_column_a[2], transform_mat_column_b[2], transform_mat_column_c[2], 0.0);
            concat_bone[3] = vec4(transform_mat_column_a[3], transform_mat_column_b[3], transform_mat_column_c[3], 1.0);

        #endif  // GPU_SKINNING

        #if defined(TANGENT)
            tan_to_obj = mat3(tangent_attrib, bitangent_attrib, normal_attrib);
        #endif

        vec3 transformed_vertex = (concat_bone * vec4(vertex_attrib, 1.0)).xyz;

        #if defined(TEMPORAL_MV) && !defined(DEPTH_ONLY)
            #if defined(GPU_SKINNING)
                mat4 prev_bone = PrevBoneMat(bone_ids[0]) * bone_weights[0];

                for (int i = 1; i < 4; i++) {
                    prev_bone += bone_weights[i] * PrevBoneMat(bone_ids[i]);
                }

                prev_bone[3] += vec4((prev_bone * vec4(morph_offsets, 0.0)).xyz, 0.0);
                vec3 taa_prev_vertex = (prev_bone * vec4(vertex_attrib, 1.0)).xyz;
            #else
                vec3 taa_prev_vertex = transformed_vertex;
            #endif
        #endif

        #if defined(FUR_SHELL) && defined(GPU_SKINNING)
        {
            // Overgrowth Online: one of the fur's layers
            vec4 swung = vec4(0.0);
            float wet = 0.0;
            for (int i = 0; i < 4; i++) {
                swung += bone_weights[i] * texelFetch(tex20, fur_base + 2 * int(bone_ids[i]));
                wet += bone_weights[i] * texelFetch(tex20, fur_base + 2 * int(bone_ids[i]) + 1).x;
            }
            fur_wet = wet;
            vec3 fur_out = FurOut(mat3(concat_bone), vertex_attrib, swung, wet);
            transformed_vertex += fur_out;
            #if defined(TEMPORAL_MV) && !defined(DEPTH_ONLY)
                taa_prev_vertex += fur_out;
            #endif
        }
        #endif

        mat4 projection_view_mat = mvp;

        // Set up varyings to pass bone matrix to fragment shader
        #ifndef DEPTH_ONLY
            orig_vert = vertex_attrib;
            body_touch = vec4(0.0);
            body_wash = 0.0;
            body_sanded = body_muddied = vec4(0.0);
            #if defined(GPU_SKINNING)
                for (int i = 0; i < 4; i++) {
                    int touch_at = touch_base + 4 * int(bone_ids[i]);
                    body_touch += bone_weights[i] * texelFetch(tex20, touch_at);
                    body_sanded += bone_weights[i] * texelFetch(tex20, touch_at + 2);
                    body_muddied += bone_weights[i] * texelFetch(tex20, touch_at + 3);
                    vec4 washed = texelFetch(tex20, touch_at + 1);
                    float wet = length(washed.xyz);
                    if (wet > 0.0) {
                        body_wash += bone_weights[i] * wet * smoothstep(0.05, -0.05, dot(washed.xyz / wet, vertex_attrib) - washed.w);
                    }
                }
            #endif
            concat_bone1 = concat_bone[0].xyz;
            concat_bone2 = concat_bone[1].xyz;

            tex_coord = tex_coord_attrib;
            morphed_tex_coord = tex_coord_attrib + morph_tex_offset_attrib;

            #ifndef NO_VELOCITY_BUF
                vel = vel_attrib;
            #endif

            tex_coord[1] = 1.0 - tex_coord[1];
            morphed_tex_coord[1] = 1.0 - morphed_tex_coord[1];
        #endif

        fur_tex_coord = fur_tex_coord_attrib;
        fur_tex_coord[1] = 1.0 - fur_tex_coord[1];

    #else  // static object

        #ifdef NO_INSTANCE_ID
            int instance_id;
        #endif

        instance_id = gl_InstanceID;

        #if defined(TANGENT)
            tan_to_obj = mat3(tangent_attrib, bitangent_attrib, normal_attrib);
        #endif

        #if defined(ATTRIB_ENVOBJ_INSTANCING)
            model_scale_frag = model_scale_attrib;
            model_rotation_quat_frag = model_rotation_quat_attrib;
            color_tint_frag = color_tint_attrib;

            #if defined(DETAILMAP4)
                detail_scale_frag = detail_scale_attrib;
            #endif
        #endif

        vec3 model_vertex = vertex_attrib;
        #ifdef CROWN_LOD
            crown_there = 1.0;
            if (crown_lod.x > 0.0) {
                model_vertex = CrownPoint(vertex_attrib, plant_stability_attrib.yz,
                                          distance(transform_vec3(GetInstancedModelScale(instance_id), GetInstancedModelRotationQuat(instance_id), model_translation_attrib, crown_heart.xyz), crown_eye));
            }
        #endif
        vec3 transformed_vertex = transform_vec3(GetInstancedModelScale(instance_id), GetInstancedModelRotationQuat(instance_id), model_translation_attrib, model_vertex);

        #ifdef LOD_FADE
        {
            float away = distance(model_translation_attrib, lod_eye);
            vec3 size = abs(GetInstancedModelScale(instance_id).xyz);
            float far = lod_range.w > 0.0 ? lod_range.w * max(size.x, max(size.y, size.z)) : lod_range.y;
            float band = max(lod_range.z, 0.0001);
            lod_fade.x = lod_range.x > 0.0 ? clamp((away / lod_range.x - 1.0 + band) / (2.0 * band), 0.0, 1.0) : 1.0;
            lod_fade.y = far > 0.0 ? clamp((away / far - 1.0 + band) / (2.0 * band), 0.0, 1.0) : 0.0;
        }
        #endif

        #ifdef PLANT
            float plant_shake = max(0.0, GetInstancedColorTint(instance_id)[3]);
            float stability = plant_stability_attrib.r;

            #ifdef GRASS_ESSENTIALS
                stability = -0.4 - vertex_attrib.y * 5.0;


                vec4 temp_vec = projection_view_mat * vec4(transformed_vertex, 1.0);
                vec4 eyePos = inv_proj_mat * temp_vec;

                float zVal = ZCLUSTERFUNC(eyePos.z);

                zVal = max(0u, min(zVal, grid_size.z - 1u));

                uvec3 g = uvec3(uvec2((temp_vec.xy / temp_vec.w * 0.5 + vec2(0.5)) * (viewport.zw - viewport.xy)) / cluster_width, zVal);

                uint decal_cluster_index = NUM_GRID_COMPONENTS * ((g.y * grid_size.x + g.x) * grid_size.z + g.z);
                uint decal_val = texelFetch(cluster_buffer, int(decal_cluster_index)).x;
                uint decal_count = (decal_val >> COUNT_BITS) & COUNT_MASK;

                if(decal_count > 0){
                    CalculateDecals(decal_val, transformed_vertex);
                }
            #endif

            vec3 vertex_offset = CalcVertexOffset(transformed_vertex, stability, time, plant_shake);
            transformed_vertex.xyz += quat_mul_vec3(GetInstancedModelRotationQuat(instance_id), vertex_offset);
        #endif

        #if defined(CARD)
        {
            vec3 size = GetInstancedModelScale(instance_id).xyz;
            card_turned = GetInstancedModelRotationQuat(instance_id);
            card_mid = vec4(transform_vec3(size, card_turned, model_translation_attrib, card_place.xyz), abs(size.y));
            card_way = CardTurn(vec4(-card_turned.xyz, card_turned.w), normalize(card_eye - card_mid.xyz));
            vec3 right = CardRight(card_way);
            // (seen from above 34 degrees it is as wide as its u says: MapGen/card_baker.cpp)
            card_spot = right * (card_way.y > 0.559 ? tex_coord_attrib.x : vertex_attrib.x) + cross(card_way, right) * vertex_attrib.y;
            transformed_vertex = card_mid.xyz + CardTurn(card_turned, card_spot) * card_mid.w;
            // (straight at the eye, to before all of the tree: what it draws is never nearer than this, so what stands in front of it hides it
            // before it is shaded)
            float off = distance(transformed_vertex, card_eye);
            transformed_vertex = mix(card_eye, transformed_vertex, max(0.1, 1.0 - 1.02 * card_place.w * card_mid.w / off));
        }
        #elif defined(PLANT) || defined(SWAYS)
        {
            // (ray tracing has this too: rt_plant.comp, raytrace.cpp)
            vec3 size = GetInstancedModelScale(instance_id).xyz;
            vec3 foot = transform_vec3(size, GetInstancedModelRotationQuat(instance_id), model_translation_attrib, wind_foot.xyz);
            float up = transformed_vertex.y - foot.y;
            #if defined(PLANT)
                vec3 crown = WindCrown(transformed_vertex, up, wind_now, time, length(transformed_vertex - cam_pos));
            #else
                const vec3 crown = vec3(0.0);
            #endif
            vec2 lean = WindLean(foot, wind_foot.w * abs(size.y), wind_now, time, distance(foot, cam_pos));
            transformed_vertex.xyz += crown + vec3(lean.x, 0.0, lean.y) * up;
        }
        #endif

        #ifdef WATERFALL
            transformed_vertex.xyz += CalcVertexOffset(transformed_vertex, 0.1, time, 1.0);
        #endif

        #if defined(WATER) && defined(BEACH)
            transformed_vertex.y += sin(time*0.5)*0.1;
        #endif

        #if defined(LIVE_WATER)
            if (water_grid.w > 0.5) {
                vec2 at = WaterPlace(vertex_attrib.xz);
                vec4 map = WaterMap(at), now = WaterNow(at);
                vec3 much = now.xyz * WaterRoom(map.y) * (1.0 - smoothstep(0.004, 0.02, now.w));
                float edge = max(abs(vertex_attrib.x), abs(vertex_attrib.z)), comes = 0.0;
                if (water_comes.x > 0.0 && map.y < 64.0 * water_comes.y) {
                    vec2 away;
                    comes = ShoreWave(at, WaterBank(at, map.y, away), WaterComes(now)).x;
                }
                transformed_vertex = vec3(at.x, map.x + (WaterHigh(at, much) + WaterMoved(at).x + comes) * smoothstep(1.0, 0.82, edge), at.y);
            }
        #endif

        vec3 temp = transformed_vertex.xyz;
        transformed_vertex.xyz = temp;
        frag_tex_coords = tex_coord_attrib;

        #ifdef SCROLL_MEDIUM
            frag_tex_coords.y -= time;
        #endif

        #ifdef SCROLL_FAST
            frag_tex_coords.y -= time * 3.0;
        #endif

        #ifdef SCROLL_SLOW
            frag_tex_coords.y -= time * 0.3;
        #endif

        #ifdef SCROLL_VERY_SLOW
            frag_tex_coords.y -= time * 0.2;
        #endif

        frag_tex_coords[1] = 1.0 - frag_tex_coords[1];

    #endif

    world_vert = transformed_vertex;

    #if defined(TEMPORAL_MV) && !defined(DEPTH_ONLY) && (defined(CHARACTER) || defined(ITEM) || defined(DETAIL_OBJECT))
        taa_clip = taa_view_proj * vec4(transformed_vertex, 1.0);
        #if defined(CHARACTER)
            taa_prev_clip = taa_prev_view_proj * vec4(taa_prev_vertex, 1.0);
        #elif defined(DETAIL_OBJECT)
            #if defined(PLANT)
                taa_prev_clip = taa_prev_view_proj * vec4(transformed_vertex - blade_bend + BladeBend(BladeBoth(blade_pushed.zw, WindBlade(blade_foot, blade_tip, wind_was, time_was) * blade_free + blade_load), blade_up, blade_tip), 1.0);
            #else
                taa_prev_clip = taa_prev_view_proj * vec4(transformed_vertex, 1.0);
            #endif
        #else
            taa_prev_clip = taa_prev_view_proj * (taa_prev_model_mat * vec4(vertex_attrib, 1.0));
        #endif
    #endif

    #ifndef SHADOW_CASCADE
	   gl_Position = projection_view_mat * vec4(transformed_vertex, 1.0);
    #if defined(DETAIL_OBJECT)
        grass_clip = gl_Position;
        #if !defined(DEPTH_ONLY)
            gl_Position.z *= 1.00001;  // (nearer by a hundred thousandth than its prepass: reversed depth)
        #endif
    #endif
    #endif  // SHADOW_CASCADE
}
#endif  // MIRROR_PASS
