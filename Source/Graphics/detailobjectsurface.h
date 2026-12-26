//-----------------------------------------------------------------------------
//           Name: detailobjectsurface.h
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

#include <Math/vec2.h>
#include <Weather/season.h>
#include <Math/vec4.h>

#include <Asset/Asset/objectfile.h>
#include <Asset/Asset/image_sampler.h>

#include <Utility/flat_hash_map.hpp>
#include <Graphics/drawbatch.h>

#include <vector>
#include <set>
#include <map>

class Model;
class LightProbeCollection;
class SceneGraph;

// One instance of a detail object
struct DetailInstance {
    // mat4 transform;    // Transformation matrix for this detail object - note: now stored separately for better bulk memory transfer patterns
    vec2 tex_coord0;     // Base texture coordinates for color/light matching - note: reduced to one coord because the other was not being used in drawing
    float embed;         // How embedded it is in the ground
    float height_scale;  // How much the height has been scaled
};

struct BatchVertex {
    GLfloat px, py, pz;  // position (0-12 bytes)
    GLfloat nx, ny, nz;  // normal (12-24 bytes)
    GLfloat tx, ty, tz;  // tangent (24-36 bytes)
    GLfloat bx, by, bz;  // bitangent (36-48 bytes)
    GLfloat tu, tv;      // texcoords (48-56 bytes)
    GLfloat rx, rz;      // (Overgrowth Online) where this blade stands in the mesh (56-64 bytes): BladeRoots
};

// A patch containing many detail object instances
struct DOPatch {
    bool calculated;
    std::vector<int> tris;
    std::vector<vec3> verts;
    std::vector<vec3> normals;
    std::vector<vec2> tex_coords;
    std::vector<vec2> tex_coords2;
    std::vector<DetailInstance> detail_instances;
    std::vector<mat4> detail_instance_transforms;
    std::vector<float> detail_instance_origins_x;
    std::vector<float> detail_instance_origins_y;
    std::vector<float> detail_instance_origins_z;
    std::vector<float> detail_instance_rank;  // (Overgrowth Online: each blade's thinning number)
    float keep = 0.0f;                        // (the share of its blades it was made with)
    vec3 sphere_center;
    float sphere_radius;
    DOPatch();
};

// A comparable array of three ints
struct TriInt {
    int val[3];
    TriInt(int a = 0, int b = 0, int c = 0);
    bool operator<(const TriInt &other) const;
    bool operator==(const TriInt &other) const;
};

namespace std {
template <>
struct hash<TriInt> {
    size_t operator()(const TriInt &k) const {
        // Compute individual hash values for first, second and third
        // http://stackoverflow.com/a/1646913/126995
        size_t res = 17;
        res = res * 31 + hash<float>()((const float)k.val[0]);
        res = res * 31 + hash<float>()((const float)k.val[1]);
        res = res * 31 + hash<float>()((const float)k.val[2]);
        return res;
    }
};
}  // namespace std

struct CalculatedPatch {
    TriInt coords;
    mutable float last_used_time;
    bool operator<(const CalculatedPatch &other) const;
    bool operator==(const CalculatedPatch &other) const;
};

namespace std {
template <>
struct hash<CalculatedPatch> {
    size_t operator()(const CalculatedPatch &k) const {
        // Compute individual hash values for first, second and third
        // http://stackoverflow.com/a/1646913/126995
        size_t res = 17;
        res = res * 31 + hash<TriInt>()(k.coords);
        res = res * 31 + hash<float>()(k.last_used_time);
        return res;
    }
};
}  // namespace std

const unsigned batch_size = 40;
// A model that contains "batch_size" copies of a model to reduce draw calls
struct BatchModel {
    bool created;
    float height;                 // The height is important for controlling how embedded it is in the base surface
    float floor = 0.0f;           // The model's lowest point, which the draw puts at 0
    VBOContainer vboc;            // The vbo containing the batch vertex, normal, and uv information
    VBOContainer vboc_el;         // The vbo containing the batch triangle indices
    unsigned instance_num_faces;  // The number of faces in each instance, so we can control how many instances we draw
    unsigned plain_num_faces = 0;  // (Overgrowth Online: its indices after those: far off, each bowed card one flat piece; 0: it has none)
    void Create(const Model &model, bool plant);
    BatchModel();
    void StartDraw();
};

// Overgrowth Online: bumped when a level object is made, moved or removed (grass re-placed around props)
extern int g_grass_occluders_version;
bool KeepsGrassOff(const std::string& decal_file);  // (only then is a decal counted there: a moving shadow made the list anew every draw, 6 ms in a forest)

class DetailObjectSurface {
    std::vector<DetailInstance> draw_detail_instances;
    std::vector<mat4> draw_detail_instance_transforms;
    size_t draw_plain_from = 0;  // (Overgrowth Online: of those, from here on in tiles far enough for the plain cards; they come nearest tiles first)
    BatchModel bm;
    ObjectFileRef ofr;
    const Model *base_model_ptr;
    int detail_model_id;
    std::vector<float> triangle_area;
    typedef ska::flat_hash_map<TriInt, DOPatch> PatchesMap;
    PatchesMap patches;
    struct Tile {
        TriInt coords;
        DOPatch* patch;
    };
    std::vector<Tile> tiles;
    struct Work;
    void PrepareTiles(const mat4& transform, Work& work);
    template <typename Covered, typename Emit>
    void GenerateGrass(const TriInt& coords, const DOPatch& patch, const mat4& transform, float keep,
                       const ImageSampler& sampler, bool reduced, const Covered& covered, const Emit& emit) const;
    void CommitGrass(const TriInt& coords, DOPatch& patch);
    int bounding_box[6];
    DrawBatch batch;
    TextureAssetRef base_color_ref;
    TextureAssetRef base_normal_ref;
    ImageSamplerRef weight_map;
    typedef ska::flat_hash_set<CalculatedPatch> CalculatedPatchesSet;
    CalculatedPatchesSet calculated_patches;
    float density;
    float normal_conform;
    float min_embed;
    float max_embed;
    float min_scale;
    float max_scale;
    float view_dist;
    float overbright;
    float jitter_degrees;
    CollisionType collision_type;
    // (the eye, the frustum and the frame its drawn instances were picked for)
    mat4 picked_view;
    float picked_planes[6][4] = {};
    float picked_fov = -1.0f;
    float picked_time = -1.0f;
    float evicted_time = -1.0f;
    int occluder_generation = 0;  // (Overgrowth Online: which props its grass was placed around)
    bool double_sided;
    bool merged_patch = false;  // (Overgrowth Online: its model is many blades in one mesh: IsBladePatch)
    bool baked_patch = false;  // (the generated maps': cards stand farther off, it needn't)
    bool big_plant = false;     // (a plant over 1.5 m across: out of the RT prepass, as a merged patch is)
    bool filler = false;        // (the generated maps' tufts and leaves a hand high: out of the RT scene too)
    Weather::Grows grows = Weather::kAlways;
    bool leafy = false;  // (Weather::Leafy)
    bool is_plant = false;  // (Overgrowth Online: grass and ground cover; thinned far out)

   public:
    float tint_weight;

    enum DetailObjectShaderType { TERRAIN,
                                  ENVOBJECT };
    void AttachTo(const Model &model, mat4 transform);
    void SetBaseTextures(const TextureAssetRef &color_ref, const TextureAssetRef &normal_ref);
    void LoadDetailModel(const std::string &path);
    static void PreDrawLayers(const std::vector<DetailObjectSurface*>& layers, const mat4& transform);
    // void GetTrisInSphere( const vec3 &center, float radius );
    void Cluster();
    // (depth_only: the depth prepass's, its cut-out alone: Overgrowth Online RT traces from it)
    void Draw(const mat4 &transform, DetailObjectShaderType shader_type, vec3 color_tint, const TextureRef &light_cube, LightProbeCollection *light_probe_collection, SceneGraph *scenegraph, bool depth_only = false);
    // Overgrowth Online (TAA): around the scene's detail objects: its motion attachments on, so that grass writes how the wind moves it (or
    // the temporal pass smears it), and off again
    static void WriteMotion(bool on);
    static bool writes_motion;
    static TriInt GetTriInt(const vec3 &pos);
    void GetTrisInPatches(mat4 transform);
    void CalcPatchInstances(const TriInt &coords, DOPatch &patch, mat4 transform);
    void ClearPatch(DOPatch &patch);
    void SetDensity(float _density);
    void SetColorTint(const vec3 &tint);
    void SetNormalConform(float _normal_conform);
    void SetMinEmbed(float _min_embed);
    void SetMaxEmbed(float _max_embed);
    void SetMinScale(float _min_scale);
    void SetMaxScale(float _max_scale);
    void LoadWeightMap(const std::string &weight_path);
    void SetViewDist(float _view_dist);
    void SetJitterDegrees(float _jitter_degrees);
    void SetOverbright(float _overbright);
    void SetCollisionType(CollisionType _collision);
    // Overgrowth Online (RT): what this frame draws (PreDrawCamera's), for the ray-traced
    // scene: its instances' transforms and their embedding, its model, colour texture,
    // height and how far it's drawn
    const std::vector<mat4>& DrawnTransforms() const { return draw_detail_instance_transforms; }
    const std::vector<DetailInstance>& DrawnInstances() const { return draw_detail_instances; }
    int DetailModelId() const { return detail_model_id; }
    TextureRef ColorTexture() const;
    float BatchHeight() const { return bm.height; }
    float BatchFloor() const { return bm.floor; }  // (the rays' copy goes down by it too, along its own up)
    float ViewDist() const { return view_dist; }
    void DrawDistances(float& near_dist, float& far_dist) const;  // (this frame's, the field of view in)
    float GoneDistance() const;  // the last of it is drawn there (envobject.vert's max_distance)
    float SinkDistanceLimit() const;  // zero for plants, otherwise the denominator of DistanceSink
    // (stones and such sank all the way from the eye on, and came up out of the ground as one walked up to them, user 12-23: the last stretch only)
    static float SinkAt(float x) { return x < 0.6f ? 0.0f : (x - 0.6f) * 2.5f; }
    float DistanceSink(float d) const;                            // (as envobject.vert sinks a blade at d)
    bool DoubleSided() const { return double_sided; }
    bool MergedPatch() const { return merged_patch; }
    bool IsPlant() const { return is_plant; }
    bool IsLeafy() const { return leafy; }
    float Stands() const { return Weather::Stands(grows); }  // (flowers, seed heads and ferns: how many at this time of the year)
    bool Stone() const { return !is_plant && !merged_patch; }     // (stands still and has no holes: a solid thing to the rays, not grass)
    bool RtLeftOut() const { return merged_patch || big_plant; }  // (not in the RT prepass: it takes its ground's light)
    bool RtFiller() const { return filler; }                      // (nor in the RT scene)
    bool Solid() const { return baked_patch; }                    // (every blade its own mesh, no holes in its picture)
    TextureRef BaseColorTexture() const { return base_color_ref.valid() ? base_color_ref->GetTextureRef() : TextureRef(); }
    vec4 AverageColor() const;                                    // (as its draw has it; w how much of its ground's colour it takes)
    float Overbright() const { return overbright; }
};
