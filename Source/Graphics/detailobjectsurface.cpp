//-----------------------------------------------------------------------------
//           Name: detailobjectsurface.cpp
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
#include "detailobjectsurface.h"

#include <array>
#include <chrono>
#include <cstdlib>
#include <Graphics/pbr_material.h>
#include <Internal/timer.h>
#include <Internal/profiler.h>
#include <Graphics/frame_timers.h>
#include <Threading/job_system.h>
#include <Internal/common.h>

#include <Graphics/model.h>
#include <Graphics/pxdebugdraw.h>
#include <Graphics/models.h>
#include <Graphics/sky.h>
#include <Graphics/shaders.h>
#include <Graphics/camera.h>
#include <Graphics/raytrace.h>
#include <Graphics/temporal.h>
#include <Weather/air.h>
#include <Weather/meadow.h>

#include <Math/vec2math.h>
#include <Math/vec3math.h>

#include <Main/scenegraph.h>
#include <Internal/config.h>
#include <Objects/envobject.h>
#include <Objects/movementobject.h>
#include <Physics/bulletobject.h>
#include <Main/engine.h>

#include <Timing/timingevent.h>
#include <Timing/intel_gl_perf.h>

#include <Physics/bulletworld.h>
#include <Utility/assert.h>
#include <Graphics/lightprobecollection.hpp>
#include <Logging/logdata.h>

#include <random>
#include <unordered_map>

#include <algorithm>
#include <map>

#define USE_SSE

static const float _tile_size = 10.0f;  // How big is each tile? (in meters)

extern char* global_shader_suffix;
extern bool g_simple_shadows;
extern bool g_level_shadows;
extern bool g_detail_objects_reduced;
extern bool g_detail_objects_reduced_dirty;
extern Timer game_timer;
extern bool g_debug_runtime_disable_detail_object_surface_draw;
extern bool g_debug_runtime_disable_detail_object_surface_pre_draw;
extern bool g_ubo_batch_multiplier_force_1x;

int num_detail_object_draw_calls;

void DetailObjectSurface::AttachTo(const Model& model, mat4 transform) {
    base_model_ptr = &model;
    triangle_area.resize(model.faces.size() / 3);
    vec3 verts[3];
    int face_index = 0;
    int vert_index;
    for (float& i : triangle_area) {
        for (unsigned j = 0; j < 3; ++j) {
            vert_index = model.faces[face_index + j] * 3;
            verts[j] = vec3(model.vertices[vert_index + 0],
                            model.vertices[vert_index + 1],
                            model.vertices[vert_index + 2]);
            verts[j] = transform * verts[j];
        }
        i = length(cross(verts[2] - verts[0], verts[1] - verts[0])) * 0.5f;
        face_index += 3;
        static const bool debug_draw = false;
        if (debug_draw) {
            vec3 pos = (verts[0] + verts[1] + verts[2]) / 3.0f;
            DebugDraw::Instance()->AddPoint(pos + vec3(0.0f, 0.2f, 0.0f), vec4(1.0f), _persistent, _DD_NO_FLAG);
        }
    }
}

// void DetailObjectSurface::GetTrisInSphere( const vec3 &center, float radius )
//{
//     BulletWorld bw;
//     bw.Init();
//     bw.InitWorld();
//     BulletObject* bo = bw.CreateStaticMesh(model_ptr);
//     TriListResults tlr;
//     TriListCallback cb(tlr);
//     bw.GetSphereCollisions(center, radius, cb);
//     const std::vector<int> &tris = cb.tri_list[bo];
//     const Model& model = *model_ptr;
//     int face_index;
//     int vert_index;
//     int tex_index;
//     vec3 verts[3];
//     vec2 tex_coords[3];
//     vec2 tex_coords2[3];
//     for(unsigned i=0; i<tris.size(); ++i){
//         face_index = tris[i]*3;
//         for(unsigned j=0; j<3; ++j){
//             vert_index = model.faces[face_index+j]*3;
//             tex_index = model.faces[face_index+j]*2;
//             verts[j] = vec3(model.vertices[vert_index+0],
//                             model.vertices[vert_index+1],
//                             model.vertices[vert_index+2]);
//             tex_coords[j] = vec2(model.tex_coords[tex_index+0],
//                                  model.tex_coords[tex_index+1]);
//             tex_coords2[j] = vec2(model.tex_coords2[tex_index+0],
//                                   model.tex_coords2[tex_index+1]);
//         }
//         unsigned num_dots = (unsigned)(triangle_area[tris[i]]*density);
//         for(unsigned j=0; j<num_dots; ++j){
//             vec2 coord(RangedRandomFloat(0.0f,1.0f),
//                        RangedRandomFloat(0.0f,1.0f));
//             if(coord[0] + coord[1] > 1){
//                 std::swap(coord[0], coord[1]);
//                 coord[0] = 1.0f - coord[0];
//                 coord[1] = 1.0f - coord[1];
//             }
//             while(coord[0] + coord[1] > 1){
//                 coord[0] = RangedRandomFloat(0.0f,1.0f);
//                 coord[1] = RangedRandomFloat(0.0f,1.0f);
//             }
//             vec3 pos = (verts[0] + (verts[1]-verts[0])*coord[0] + (verts[2]-verts[0])*coord[1]);///3.0f;
//             if(distance_squared(pos, center)<radius*radius){
//                 mat4 matrix;
//                 matrix.SetRotationY(RangedRandomFloat(0.0f,6.28f));
//                 matrix.SetTranslationPart(pos+vec3(0.0f,0.1f,0.0f));
//                 vec2 tex_coord;
//                 vec2 tex_coord2;
//                 tex_coord = (tex_coords[0] + (tex_coords[1]-tex_coords[0])*coord[0] + (tex_coords[2]-tex_coords[0])*coord[1]);
//                 tex_coord2 = (tex_coords2[0] + (tex_coords2[1]-tex_coords2[0])*coord[0] + (tex_coords2[2]-tex_coords2[0])*coord[1]);
//                 DetailInstance di;
//                 di.transform = matrix;
//                 di.tex_coord[0] = tex_coord;
//                 di.tex_coord[1] = tex_coord2;
//                 TriInt ti = GetTriInt(pos);
//                 DOPatch& current_patch = patches[ti];
//                 current_patch.detail_instances.push_back(di);
//                 #if defined(USE_SSE)
//                     vec4 centerVec4 = Mat4Vec4SimdMul(di.transform, vec4(model.bounding_sphere_origin));
//                     vec3 center = *(vec3*)&centerVec4;
//                 #else
//                     vec3 center = di.transform * model.bounding_sphere_origin;
//                 #endif
//                 current_patch.detail_instance_origins_x.push_back(center.x());
//                 current_patch.detail_instance_origins_y.push_back(center.y());
//                 current_patch.detail_instance_origins_z.push_back(center.z());
//                 //detail_instances.push_back(di);
//                 //DebugDraw::Instance()->AddPoint(pos+vec3(0.0f,0.2f,0.0f), vec4(1.0f), _persistent, 0);
//             }
//         }
//     }
//     PatchesMap::iterator iter;
//     for(iter = patches.begin(); iter != patches.end(); ++iter){
//         DOPatch &patch = iter->second;
//         vec3 sphere_center;
//         for(unsigned j=0; j<patch.detail_instances.size(); ++j){
//             sphere_center += patch.detail_instances[j].transform.GetTranslationPart();
//         }
//         sphere_center /= (float)patch.detail_instances.size();
//         float least_distance = distance_squared(sphere_center, patch.detail_instances[0].transform.GetTranslationPart());
//         for(unsigned j=0; j<patch.detail_instances.size(); ++j){
//             least_distance = max(least_distance,
//                 distance_squared(sphere_center, patch.detail_instances[j].transform.GetTranslationPart()));
//         }
//         patch.sphere_center = sphere_center;
//         patch.sphere_radius = sqrtf(least_distance);
//     }
//     /*PatchesMap::iterator iter;
//     for(iter = patches.begin(); iter != patches.end(); ++iter){
//         vec3 patch_color;
//         patch_color[0] = RangedRandomFloat(0.0f,1.0f);
//         patch_color[1] = RangedRandomFloat(0.0f,1.0f);
//         patch_color[2] = RangedRandomFloat(0.0f,1.0f);
//
//         const std::vector<DetailInstance> &di_vec = iter->second;
//         for(unsigned j=0; j<di_vec.size(); ++j){
//             if(rand()%20 == 0){
//                 DebugDraw::Instance()->AddPoint(di_vec[j].transform.GetTranslationPart()+vec3(0.0f,0.2f,0.0f), patch_color, _persistent, 0);
//             }
//         }
//     }*/
//
//     //Cluster();
// }

void DetailObjectSurface::GetTrisInPatches(mat4 transform) {
    const Model& model = *base_model_ptr;
    int face_index;
    int vert_index;
    int tex_index;
    vec3 verts[3];
    vec3 normals[3];
    vec2 tex_coords[3];
    vec2 tex_coords2[3];
    TriInt patch_vert[3];
    TriInt patch_bounds[2];

    bounding_box[0] = INT_MAX;
    bounding_box[1] = INT_MIN;
    bounding_box[2] = INT_MAX;
    bounding_box[3] = INT_MIN;
    bounding_box[4] = INT_MAX;
    bounding_box[5] = INT_MIN;

    for (int i = 0, len = base_model_ptr->faces.size() / 3; i < len; ++i) {
        face_index = i * 3;
        for (unsigned j = 0; j < 3; ++j) {
            vert_index = model.faces[face_index + j] * 3;
            tex_index = model.faces[face_index + j] * 2;
            verts[j] = vec3(model.vertices[vert_index + 0],
                            model.vertices[vert_index + 1],
                            model.vertices[vert_index + 2]);
            verts[j] = transform * verts[j];
            normals[j] = vec3(model.normals[vert_index + 0],
                              model.normals[vert_index + 1],
                              model.normals[vert_index + 2]);
            normals[j] = normalize(transform.GetRotatedvec3(normals[j]));
            tex_coords[j] = vec2(model.tex_coords[tex_index + 0],
                                 model.tex_coords[tex_index + 1]);
            tex_coords2[j] = vec2(model.tex_coords2[tex_index + 0],
                                  model.tex_coords2[tex_index + 1]);
            patch_vert[j] = GetTriInt(verts[j]);
        }
        patch_bounds[0] = patch_vert[0];
        patch_bounds[1] = patch_vert[0];
        for (unsigned k = 0; k < 3; ++k) {
            for (unsigned j = 1; j < 3; ++j) {
                patch_bounds[0].val[k] = min(patch_bounds[0].val[k], patch_vert[j].val[k]);
                patch_bounds[1].val[k] = max(patch_bounds[1].val[k], patch_vert[j].val[k]);
            }
        }
        for (int x_patch = patch_bounds[0].val[0]; x_patch <= patch_bounds[1].val[0]; ++x_patch) {
            for (int y_patch = patch_bounds[0].val[1]; y_patch <= patch_bounds[1].val[1]; ++y_patch) {
                for (int z_patch = patch_bounds[0].val[2]; z_patch <= patch_bounds[1].val[2]; ++z_patch) {
                    bounding_box[0] = min(bounding_box[0], x_patch);
                    bounding_box[1] = max(bounding_box[1], x_patch);
                    bounding_box[2] = min(bounding_box[2], y_patch);
                    bounding_box[3] = max(bounding_box[3], y_patch);
                    bounding_box[4] = min(bounding_box[4], z_patch);
                    bounding_box[5] = max(bounding_box[5], z_patch);
                    TriInt ti(x_patch, y_patch, z_patch);
                    DOPatch& patch = patches[ti];
                    patch.tris.push_back(i);
                    for (int k = 0; k < 3; ++k) {
                        patch.verts.push_back(verts[k]);
                        patch.normals.push_back(normals[k]);
                        patch.tex_coords.push_back(tex_coords[k]);
                        patch.tex_coords2.push_back(tex_coords2[k]);
                    }
                }
            }
        }
    }
    // (Overgrowth Online: the patch map is complete here. Keep its occupied tiles in the old x/y/z order.)
    tiles.clear();
    tiles.reserve(patches.size());
    for (auto& p : patches) tiles.push_back({p.first, &p.second});
    std::sort(tiles.begin(), tiles.end(), [](const Tile& a, const Tile& b) { return a.coords < b.coords; });
}

static bool IsBladePatch(const Model& model);

void DetailObjectSurface::LoadDetailModel(const std::string& path) {
    ofr = Engine::Instance()->GetAssetManager()->LoadSync<ObjectFile>(path);
    double_sided = ofr->double_sided;
    is_plant = ofr->shader_name.find("plant") != std::string::npos || ofr->shader_name.find("PLANT") != std::string::npos;
    grows = Weather::GrowsAs(path);
    leafy = Weather::Leafy(path);
    if (Graphics::Instance()->config_.detail_object_lowres()) {
        std::string model_name = ofr->model_name.substr(0, ofr->model_name.rfind('.')) + "_low" + ofr->model_name.substr(ofr->model_name.rfind('.'));
        if (FindFilePath(model_name, kAnyPath, false).isValid())
            detail_model_id = Models::Instance()->loadModel(model_name);
        else
            detail_model_id = Models::Instance()->loadModel(ofr->model_name);
    } else
        detail_model_id = Models::Instance()->loadModel(ofr->model_name);
    // (a fern or a fallen bough is as wide as that too, but one plant: as a patch it was lit as thin blades are, striped by the grass about it,
    // and stretched with distance, user 12-24)
    merged_patch = path.find("/Plants/Trees/") == std::string::npos && IsBladePatch(Models::Instance()->GetModel(detail_model_id));
    baked_patch = path.find("/Forest/blades.") != std::string::npos;
    // (a plant over 1.5 m across, a fern or a fallen bough: its leaves sway far off the still copy the rays meet,
    // so it shadowed itself somewhere else each frame, flickering with RT shadows and GI, user 12-21)
    const Model& model = Models::Instance()->GetModel(detail_model_id);
    float lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};
    for (size_t i = 0; i < model.vertices.size(); ++i) {
        lo[i % 3] = i < 3 ? model.vertices[i] : min(lo[i % 3], model.vertices[i]);
        hi[i % 3] = i < 3 ? model.vertices[i] : max(hi[i % 3], model.vertices[i]);
    }
    // (the generated maps' filler: thousands of tufts and leaves a hand high. No shadow of theirs is missed, and in the RT
    // scene they cost 5 to 12 ms a frame)
    filler = path.find("/fallen_leaves.") != std::string::npos || path.find("/sprig.") != std::string::npos;
    big_plant = is_plant && (filler || max(hi[0] - lo[0], hi[2] - lo[2]) > 1.5f);
}

#ifdef USE_SSE
static vec4 Mat4Vec4SimdMul(const mat4& lhsMat, const vec4& rhsVec) {
    __m128 simdMat[4];
    simdMat[0] = _mm_load_ps(&lhsMat.entries[0]);
    simdMat[1] = _mm_load_ps(&lhsMat.entries[4]);
    simdMat[2] = _mm_load_ps(&lhsMat.entries[8]);
    simdMat[3] = _mm_load_ps(&lhsMat.entries[12]);

    __m128 simdVec;
    simdVec = _mm_load_ps(&rhsVec.entries[0]);

    __m128 v0 = _mm_shuffle_ps(simdVec, simdVec, _MM_SHUFFLE(0, 0, 0, 0));
    __m128 v1 = _mm_shuffle_ps(simdVec, simdVec, _MM_SHUFFLE(1, 1, 1, 1));
    __m128 v2 = _mm_shuffle_ps(simdVec, simdVec, _MM_SHUFFLE(2, 2, 2, 2));
    __m128 v3 = _mm_shuffle_ps(simdVec, simdVec, _MM_SHUFFLE(3, 3, 3, 3));

    __m128 m0 = _mm_mul_ps(simdMat[0], v0);
    __m128 m1 = _mm_mul_ps(simdMat[1], v1);
    __m128 m2 = _mm_mul_ps(simdMat[2], v2);
    __m128 m3 = _mm_mul_ps(simdMat[3], v3);

    __m128 a0 = _mm_add_ps(m0, m1);
    __m128 a1 = _mm_add_ps(m2, m3);
    __m128 a2 = _mm_add_ps(a0, a1);

    vec4 result;
    _mm_store_ps(&result.entries[0], a2);

    return result;
}
#endif

// Overgrowth Online (user 12-16): no grass growing through props. A blade whose root has a
// prop on top of it (a short ray down onto that prop's collision; its box when it has none)
// isn't placed. Props = the level's objects that aren't plants, ground pieces carrying grass
// of their own, or big (rocks, ruins: over 12 m). A prop made, moved or removed (the editor)
// re-places the grass of the tiles around it alone, at most 4 times a second (re-placing all
// of it on every object move cost 200 ms spikes 4 times a second on Slaver Camp, 12-16)
int g_grass_occluders_version = 1;
// (a rug is a decal; the others, a character's soft shadow, blood, footprints, don't matter to the grass)
bool KeepsGrassOff(const std::string& decal_file) {
    return decal_file.find("/rugs/") != std::string::npos;
}
namespace {
struct GrassOccluder {
    Object* obj;
    EnvObject* env;  // (a prop: its collision is tested; null for a rug, a decal: its box alone)
    mat4 to_local;
    vec3 lo, hi;  // (its model's box, a little bigger, in its own space)
    vec3 core_lo, core_hi;  // (the box itself)
    vec3 center;
    float radius;
    float top;  // (world: the ray starts here)
};
std::vector<GrassOccluder> g_grass_occluders;
int g_grass_occluders_built = 0;
int g_grass_occluders_generation = 0;
std::vector<vec4> g_grass_dirty;  // (where props changed since the last re-placement: sphere xyz, radius)
struct GrassDirtyStep {
    int generation;
    std::vector<vec4> spheres;
};
std::vector<GrassDirtyStep> g_grass_history;  // (the last few re-placements, for surfaces drawn less often)
const size_t kGrassHistory = 32;
float g_grass_occluders_time = -100.0f;
const float kGrassOccluderMaxSize = 12.0f;
const float kGrassOccluderMargin = 0.08f;

bool SameOccluder(const GrassOccluder& a, const GrassOccluder& b) {
    if (distance_squared(a.center, b.center) > 1e-6f || fabsf(a.radius - b.radius) > 1e-4f) {
        return false;
    }
    for (int i = 0; i < 16; ++i) {
        if (fabsf(a.to_local.entries[i] - b.to_local.entries[i]) > 1e-4f) {
            return false;
        }
    }
    return true;
}

void RebuildGrassOccluders() {
    std::vector<GrassOccluder> before;
    before.swap(g_grass_occluders);
    SceneGraph* sg = Engine::Instance()->GetSceneGraph();
    if (!sg) {
        return;
    }
    for (Object* obj : sg->objects_) {
        if (!obj) {
            continue;
        }
        EnvObject* eo = nullptr;
        vec3 lo_model, hi_model;
        float margin = kGrassOccluderMargin, below = 0.3f;
        if (obj->GetType() == _env_object) {
            eo = static_cast<EnvObject*>(obj);
            // (gear worn by a character moves with it every frame: not a prop)
            if (eo->placeholder_ || eo->attached_ || eo->HasDetailObjectSurfaces() || !eo->ofr.valid() || eo->model_id_ < 0) {
                continue;
            }
            const std::string& shader = eo->ofr->shader_name;
            if (shader.find("plant") != std::string::npos || shader.find("PLANT") != std::string::npos) {
                continue;
            }
            const Model& model = Models::Instance()->GetModel(eo->model_id_);
            lo_model = model.min_coords;
            hi_model = model.max_coords;
        } else if (obj->GetType() == _decal_object && KeepsGrassOff(obj->obj_file)) {
            // (a rug is a decal: its box, the unit cube, lies on the ground; no margin, the
            // rug's picture may not reach its box's edge)
            lo_model = vec3(-0.5f);
            hi_model = vec3(0.5f);
            margin = 0.0f;
            below = 0.0f;
        } else {
            continue;
        }
        const mat4& t = obj->GetTransform();
        vec3 axis(length(t.GetRotatedvec3(vec3(1.0f, 0.0f, 0.0f))), length(t.GetRotatedvec3(vec3(0.0f, 1.0f, 0.0f))),
                  length(t.GetRotatedvec3(vec3(0.0f, 0.0f, 1.0f))));
        if (axis[0] < 1e-4f || axis[1] < 1e-4f || axis[2] < 1e-4f) {
            continue;
        }
        vec3 extent = (hi_model - lo_model) * axis;
        if (max(extent[0], max(extent[1], extent[2])) > kGrassOccluderMaxSize) {
            continue;
        }
        GrassOccluder o;
        o.obj = obj;
        o.env = eo;
        o.to_local = invert(t);
        for (int i = 0; i < 3; ++i) {
            o.lo[i] = lo_model[i] - margin / axis[i];
            o.hi[i] = hi_model[i] + margin / axis[i];
            o.core_lo[i] = lo_model[i];
            o.core_hi[i] = hi_model[i];
        }
        o.lo[1] = lo_model[1] - below / axis[1];  // (a prop resting a little above the ground)
        o.center = t * ((lo_model + hi_model) * 0.5f);
        o.radius = length(extent) * 0.5f + margin;
        o.top = o.center[1] + o.radius + 0.05f;
        g_grass_occluders.push_back(o);
    }
    // (what changed: made, moved or removed props, where they were and are)
    std::unordered_map<const Object*, const GrassOccluder*> was;
    for (const GrassOccluder& o : before) {
        was[o.obj] = &o;
    }
    for (const GrassOccluder& o : g_grass_occluders) {
        auto it = was.find(o.obj);
        if (it != was.end() && SameOccluder(*it->second, o)) {
            was.erase(it);
            continue;
        }
        g_grass_dirty.push_back(vec4(o.center, o.radius));
        if (it != was.end()) {
            g_grass_dirty.push_back(vec4(it->second->center, it->second->radius));
            was.erase(it);
        }
    }
    for (auto& gone : was) {
        g_grass_dirty.push_back(vec4(gone.second->center, gone.second->radius));
    }
}

// (the list always current: it holds the objects themselves, so never one removed since)
void EnsureGrassOccluders() {
    if (g_grass_occluders_built != g_grass_occluders_version) {
        g_grass_occluders_built = g_grass_occluders_version;
        RebuildGrassOccluders();
    }
}

// (the props close_by this patch's ground: its triangles' box)
void GrassOccludersNear(const std::vector<vec3>& verts, const std::vector<GrassOccluder>& occluders,
                        std::vector<const GrassOccluder*>& close_by) {
    close_by.clear();
    if (verts.empty() || occluders.empty()) {
        return;
    }
    vec3 lo = verts[0], hi = verts[0];
    for (const vec3& v : verts) {
        for (int i = 0; i < 3; ++i) {
            lo[i] = min(lo[i], v[i]);
            hi[i] = max(hi[i], v[i]);
        }
    }
    for (const GrassOccluder& o : occluders) {
        bool apart = false;
        for (int i = 0; i < 3; ++i) {
            if (o.center[i] + o.radius < lo[i] - 0.5f || o.center[i] - o.radius > hi[i] + 0.5f) {
                apart = true;
            }
        }
        if (!apart) {
            close_by.push_back(&o);
        }
    }
}

bool GrassCovered(const vec3& pos, const std::vector<const GrassOccluder*>& close_by) {
    for (const GrassOccluder* o : close_by) {
        if (distance_squared(pos, o->center) > o->radius * o->radius) {
            continue;
        }
        vec3 local = o->to_local * pos;
        if (local[0] < o->lo[0] || local[0] > o->hi[0] || local[1] < o->lo[1] || local[1] > o->hi[1] ||
            local[2] < o->lo[2] || local[2] > o->hi[2]) {
            continue;
        }
        BulletObject* body = o->env ? o->env->bullet_object_ : nullptr;
        SceneGraph* sg = Engine::Instance()->GetSceneGraph();
        if (!body || !body->body || !sg || !sg->bullet_world_) {
            return true;  // (no collision: its box)
        }
        // (one ray: at the root when it's under the box itself, else from the margin's edge, a
        // little toward the prop: the ground under a rug's edge too)
        vec3 at = pos;
        if (local[0] < o->core_lo[0] || local[0] > o->core_hi[0] || local[2] < o->core_lo[2] || local[2] > o->core_hi[2]) {
            vec3 in = o->center - pos;
            in[1] = 0.0f;
            float len = length(in);
            if (len > 1e-4f) {
                at += in * (kGrassOccluderMargin / len);
            }
        }
        PROFILER_RANGE(ray_timer, "Grass coverage rays", 64);
        if (sg->bullet_world_->CheckRayCollisionObj(vec3(at[0], o->top, at[2]), vec3(at[0], pos[1] - 0.05f, at[2]), *body, NULL, NULL) != -1) {
            return true;
        }
    }
    return false;
}
}  // namespace

// Overgrowth Online (user 12-16: "grass grows when you get close"): stock grass sank into the
// ground with distance, half sunk at half its view distance. Plants now draw full out to the
// level's distance (near), then thin with distance out to grass_distance x that (far, config,
// default 3): a blade stays while its rank (its own random number) is under (near / d)^2,
// sinking away as the line passes it; the rest are drawn wider (the shader) so the ground still
// reads grassy. Far tiles are made with only the blades they show. Only the last 20% before far
// sinks, softly. Other detail objects (stones) as before
float GrassDistanceMult() {
    static float mult = -1.0f;
    static int frame = -1;
    if (frame != (int)game_timer.game_time) {  // (read about once a second)
        frame = (int)game_timer.game_time;
        float m = config["grass_distance"].toNumber<float>();
        mult = m < 1.0f ? 3.0f : min(m, 6.0f);
    }
    return mult;
}

static float GrassKeep(float d, float near_dist, bool patch) {
    // (cards: near / d, gentler than the square, now that the ones left aren't drawn wider (envobject.vert); fewer
    // go, and each over a longer way, user 12-21: "grass pops in 10-20 m")
    return d <= near_dist ? 1.0f : patch ? square(near_dist / d) : near_dist / d;
}

// Overgrowth Online: some grass is a patch of many blades as one mesh, much wider than tall
// (GrassTest/merged_grass.obj, 3 to 5 m across in the first campaign's beach and watchtower levels)
static bool IsBladePatch(const Model& model) {
    const std::vector<GLfloat>& v = model.vertices;
    if (v.size() < 3) {
        return false;
    }
    float lo[3] = {v[0], v[1], v[2]}, hi[3] = {v[0], v[1], v[2]};
    for (size_t i = 0; i < v.size(); ++i) {
        lo[i % 3] = min(lo[i % 3], v[i]);
        hi[i % 3] = max(hi[i % 3], v[i]);
    }
    return max(hi[0] - lo[0], hi[2] - lo[2]) > (hi[1] - lo[1]) * 2.0f;
}

// (those levels give it 10 and 20 m, other grass has 30 to 100: it faded into the ground's
// colour and was gone while the rest still stood, user 12-19)
static const float kPatchFar = 90.0f;

void DetailObjectSurface::DrawDistances(float& near_dist, float& far_dist) const {
    Camera* cam = ActiveCameras::Get();
    const float fov_scale = cam ? min(3.0f, 90.0f / cam->GetFOV()) : 1.0f;
    near_dist = view_dist * fov_scale;
    far_dist = is_plant ? near_dist * GrassDistanceMult() : near_dist;
    if (is_plant && merged_patch && !baked_patch) {
        far_dist = max(far_dist, kPatchFar * fov_scale * GrassDistanceMult() / 3.0f);
    }
}

float DetailObjectSurface::GoneDistance() const {
    float near_dist, far_dist;
    DrawDistances(near_dist, far_dist);
    return max(0.01f, far_dist);
}

float DetailObjectSurface::SinkDistanceLimit() const {
    float near_dist, far_dist;
    DrawDistances(near_dist, far_dist);
    return is_plant ? 0.0f : max(0.01f, far_dist);
}

float DetailObjectSurface::DistanceSink(float d) const {
    const float limit = SinkDistanceLimit();
    return limit ? SinkAt(d / limit) : 0.0f;  // plants dissolve in place
}

// Overgrowth Online: from here on a tuft's cards are drawn flat, two triangles each and not the twelve of a card that is bowed and has two
// sides (most of the grass's triangles were beyond it, each smaller than a pixel). Config grass_plain_from; 1000 and more: never
static float GrassPlainFrom() {
    static float from = 0.0f;
    static int frame = -1;
    if (frame != (int)game_timer.wall_time) {
        frame = (int)game_timer.wall_time;
        from = config["grass_plain_from"].toNumber<float>();
        from = from <= 0.0f ? 24.0f : from;
    }
    Camera* cam = ActiveCameras::Get();
    return from * (cam ? min(3.0f, 90.0f / cam->GetFOV()) : 1.0f);
}

static bool GrassJobsEnabled(const char* name) {
    const char* value = std::getenv(name);
    return !value || strcmp(value, "0") != 0;
}

struct DetailObjectSurface::Work {
    struct Output {
        DetailObjectSurface* layer;
        size_t offset = 0;
        size_t plain_from = 0;
        std::vector<DetailInstance> instances;
        std::vector<mat4> transforms;
        std::vector<uint32_t> visible;
    };
    struct Task {
        size_t first, last, plain_from;  // (plain_from: the first of the tiles far off)
        bool plant, patch;
        float near_dist, far_dist, radius;
    };
    std::vector<DOPatch*> patches;
    std::vector<Task> tasks;
    std::vector<Output> outputs;
    std::vector<Output> reference;
    bool parallel, check;
    // 16-aligned: AppendGrass reads the matrix with _mm_load_ps; at 88 bytes every
    // second entry of the vector was misaligned (crash in the parallel grass build).
    struct alignas(16) Candidate {
        DetailInstance instance;
        mat4 matrix;
        float rank;
        bool covered;
    };
    struct Build {
        Tile tile;
        float keep;
        std::vector<const GrassOccluder*> near_props;
        std::vector<Candidate> candidates;
        DOPatch result;
    };
    // Scratch is retained between waves. Never queue a whole row against one
    // clock reading. At most four distant tiles can be in flight at the cutoff.
    std::array<Build, 8> builds;
    int wave_size = 0;
    int count = 0;
    void Flush(DetailObjectSurface& layer, const mat4& transform, const Model& model);
    static void Serial(const DetailObjectSurface& layer, const TriInt& coords, const DOPatch& source, float keep,
                       const mat4& transform, const vec4& origin, DOPatch& result);
    // (Overgrowth Online: building tiles is spread over frames: crossing a tile's edge on the run built a whole new
    // row of them, of every layer, in one frame, a spike each 10 m, user 12-21. Near ones are built at once)
    std::chrono::steady_clock::time_point build_start;
    bool BuildTimeLeft() const { return std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - build_start).count() < 1.5f; }

    static void Pick(Camera* cam, DOPatch& patch, bool is_plant, bool blade_patch, float near_dist, float temp_view_dist, float radius, Output& out) {
        const vec3 cam_pos = cam->GetPos();
        const float cull_dist_squared = square(temp_view_dist + radius);
        auto& is_visible = out.visible;
        if (!patch.detail_instances.empty()) {
            float square_patch_dist = distance_squared(patch.sphere_center, cam_pos);
            if (square_patch_dist < square(temp_view_dist + patch.sphere_radius)) {
                int in_frustum = cam->checkSphereInFrustum(patch.sphere_center, patch.sphere_radius);
                if (in_frustum == 2 && square_patch_dist > square(temp_view_dist - patch.sphere_radius)) {
                    in_frustum = 1;
                }
                const bool thin = is_plant && sqrtf(square_patch_dist) + patch.sphere_radius > near_dist;
                if (in_frustum == 2 && thin) {
                    in_frustum = 1;
                }
                if (in_frustum == 1) {
                    is_visible.clear();
                    is_visible.resize(patch.detail_instances.size());
                    cam->checkSpheresInFrustum(patch.detail_instances.size(), &patch.detail_instance_origins_x[0], &patch.detail_instance_origins_y[0], &patch.detail_instance_origins_z[0], radius, cull_dist_squared, &is_visible[0]);
                    for (int l = 0, len = patch.detail_instances.size(); l < len; ++l) {
                        if (!is_visible[l]) {
                            continue;
                        }
                        if (!thin) {
                            out.instances.push_back(patch.detail_instances[l]);
                            out.transforms.push_back(patch.detail_instance_transforms[l]);
                            continue;
                        }
                        const float d = sqrtf(square(patch.detail_instance_origins_x[l] - cam_pos[0]) +
                                              square(patch.detail_instance_origins_y[l] - cam_pos[1]) +
                                              square(patch.detail_instance_origins_z[l] - cam_pos[2]));
                        const float keep = GrassKeep(d, near_dist, blade_patch);
                        const float rank = patch.detail_instance_rank[l];
                        if (rank >= keep) {
                            continue;
                        }
                        DetailInstance di = patch.detail_instances[l];
                        const float fade = min(1.0f, (keep - rank) / (0.6f * keep));  // (over a longer way, user 12-21)
                        if (fade < 1.0f) {
                            di.embed = -(1.0f - fade);
                        }
                        out.instances.push_back(di);
                        out.transforms.push_back(patch.detail_instance_transforms[l]);
                    }
                } else if (in_frustum == 2) {
                    out.instances.insert(out.instances.end(), patch.detail_instances.begin(), patch.detail_instances.end());
                    out.transforms.insert(out.transforms.end(), patch.detail_instance_transforms.begin(), patch.detail_instance_transforms.end());
                }
            }
        }
    }
};

void DetailObjectSurface::PreDrawLayers(const std::vector<DetailObjectSurface*>& layers, const mat4& transform) {
    if (layers.empty() || Graphics::Instance()->drawing_shadow) return;  // (no shadow map draws grass: it was picked for their view too, up to a millisecond a frame)
    PROFILER_ZONE(g_profiler_ctx, "Calculate visible detail instances");
    static thread_local Work scratch;
    Work& work = scratch;
    work.tasks.clear();
    work.patches.clear();
    work.parallel = config["cull_areas"].toNumber<bool>();
    work.check = work.parallel && config["cull_check"].toNumber<bool>();
    static const bool build = GrassJobsEnabled("OGMP_GRASS_BUILD");
    work.wave_size = build && work.parallel ? std::min((int)work.builds.size(), Jobs::WorkerCount() + 1) : 0;
    work.reference.clear();
    work.build_start = std::chrono::steady_clock::now();
    {
        PROFILER_ZONE(g_profiler_ctx, "Prepare grass tiles");
        for (auto* layer : layers) layer->PrepareTiles(transform, work);
    }
    if (work.tasks.empty() && !work.check) return;
    Camera* cam = ActiveCameras::Get();
    auto& tasks = work.tasks;
    {
        PROFILER_ZONE(g_profiler_ctx, "Cull grass layers and tiles");
        auto run = [&](int begin, int end) {
            for (int i = begin; i < end; ++i) {
                const auto& task = tasks[i];
                auto& out = work.outputs[i];
                out.instances.clear();
                out.transforms.clear();
                out.plain_from = 0;
                for (size_t j = task.first; j < task.last; ++j) {
                    if (j <= task.plain_from) out.plain_from = out.instances.size();
                    Work::Pick(cam, *work.patches[j], task.plant, task.patch, task.near_dist, task.far_dist, task.radius, out);
                }
                if (task.plain_from >= task.last) out.plain_from = out.instances.size();
            }
        };
        Jobs::ParallelFor(Jobs::JobCategory::Grass, (int)tasks.size(), 2, run);
    }
    {
        PROFILER_ZONE(g_profiler_ctx, "Collect grass in tile order");
        static const bool collect = GrassJobsEnabled("OGMP_GRASS_COLLECT");
        const bool parallel = collect && tasks.size() >= 4 && Jobs::WorkerCount() > 0;
        size_t total = 0;
        for (size_t i = 0; i < tasks.size(); ++i) {
            auto& out = work.outputs[i];
            if (FrameTimers::g_on && tasks[i].plant) {
                FrameTimers::workload.grass_tiles += tasks[i].last - tasks[i].first;
                FrameTimers::workload.grass_instances += out.instances.size();
            }
            auto& instances = out.layer->draw_detail_instances;
            auto& transforms = out.layer->draw_detail_instance_transforms;
            if (i == 0 || work.outputs[i - 1].layer != out.layer) out.layer->draw_plain_from = 0;
            out.layer->draw_plain_from += out.plain_from;  // (once a tile is far all after it are: they give 0)
            if (!parallel) {
                instances.insert(instances.end(), out.instances.begin(), out.instances.end());
                transforms.insert(transforms.end(), out.transforms.begin(), out.transforms.end());
                continue;
            }
            // PrepareTiles appends all tasks for one layer contiguously.
            if (i == 0 || work.outputs[i - 1].layer != out.layer) total = instances.size();
            out.offset = total;
            total += out.instances.size();
            if (i + 1 == tasks.size() || work.outputs[i + 1].layer != out.layer) {
                instances.resize(total);
                transforms.resize(total);
            }
        }
        if (parallel) {
            Jobs::ParallelFor(Jobs::JobCategory::Grass, (int)tasks.size(), 2, [&](int begin, int end) {
                for (int i = begin; i < end; ++i) {
                    const auto& out = work.outputs[i];
                    if (out.instances.empty()) continue;
                    std::copy(out.instances.begin(), out.instances.end(), out.layer->draw_detail_instances.begin() + out.offset);
                    std::copy(out.transforms.begin(), out.transforms.end(), out.layer->draw_detail_instance_transforms.begin() + out.offset);
                }
            });
        }
    }
    if (work.check) {
        PROFILER_ZONE(g_profiler_ctx, "Check grass visibility");
        for (const auto& ref : work.reference) {
            const auto& instances = ref.layer->draw_detail_instances;
            const auto& transforms = ref.layer->draw_detail_instance_transforms;
            if (instances.size() != ref.instances.size() || transforms.size() != ref.transforms.size() ||
                (!instances.empty() && (memcmp(instances.data(), ref.instances.data(), instances.size() * sizeof(DetailInstance)) ||
                                        memcmp(transforms.data(), ref.transforms.data(), transforms.size() * sizeof(mat4))))) {
                LOGE << "cull_check grass " << ref.layer->ofr->path_ << " expected " << ref.instances.size()
                     << " got " << instances.size() << std::endl;
                break;
            }
        }
    }
}

void DetailObjectSurface::PrepareTiles(const mat4& transform, Work& work) {
    if (g_debug_runtime_disable_detail_object_surface_pre_draw) {
        return;
    }

    Camera* cam = ActiveCameras::Get();
    {
        // Overgrowth Online: once a frame for a view. The shadows' pass has the picture's eye but its last cascade's
        // frustum (applyShadowViewpoint): taken for the picture's, grass ended a few steps away (user 12-20)
        const mat4 view = cam->GetViewMatrix();
        EnsureGrassOccluders();
        if (picked_time == game_timer.wall_time && picked_fov == cam->GetFOV() && g_grass_dirty.empty() && occluder_generation == g_grass_occluders_generation &&
            !g_detail_objects_reduced_dirty && memcmp(picked_view.entries, view.entries, sizeof(view.entries)) == 0 && memcmp(picked_planes, cam->frustumPlanes, sizeof(picked_planes)) == 0) {
            return;
        }
        picked_view = view;
        memcpy(picked_planes, cam->frustumPlanes, sizeof(picked_planes));
        picked_fov = cam->GetFOV();
        picked_time = game_timer.wall_time;
    }

    draw_detail_instances.clear();
    draw_detail_instance_transforms.clear();

    float near_dist, temp_view_dist;
    DrawDistances(near_dist, temp_view_dist);  // (temp_view_dist: how far it's drawn, far)
    const int _tile_radius = (int)ceilf((temp_view_dist) / _tile_size);  // How many tiles are visible in each direction
    vec3 cam_pos = cam->GetPos();

    TriInt cam_ti = GetTriInt(cam_pos);

    // (props made, moved or removed: the grass around placed again; once for all surfaces)
    {
        PROFILER_ZONE(g_profiler_ctx, "Grass: prop list");
        EnsureGrassOccluders();
    }
    if (!g_grass_dirty.empty() &&
        (game_timer.wall_time - g_grass_occluders_time > 0.25f || game_timer.wall_time < g_grass_occluders_time)) {
        g_grass_occluders_time = game_timer.wall_time;
        GrassDirtyStep step;
        step.generation = ++g_grass_occluders_generation;
        step.spheres.swap(g_grass_dirty);
        LOGD << "Grass: placed again near " << step.spheres.size() << " props (" << step.generation << ")" << std::endl;
        g_grass_history.push_back(step);
        if (g_grass_history.size() > kGrassHistory) {
            g_grass_history.erase(g_grass_history.begin());
        }
    }
    if (occluder_generation != g_grass_occluders_generation) {
        // (the tiles near what changed placed again when next seen; all of them when this
        // surface wasn't drawn for longer than the history goes back)
        bool all = g_grass_history.empty() || g_grass_history.front().generation > occluder_generation + 1;
        for (const CalculatedPatch& cp : calculated_patches) {
            const TriInt& c = cp.coords;
            bool hit = all;
            for (size_t h = 0; h < g_grass_history.size() && !hit; ++h) {
                if (g_grass_history[h].generation <= occluder_generation) {
                    continue;
                }
                for (const vec4& d : g_grass_history[h].spheres) {
                    bool apart = false;
                    for (int i = 0; i < 3; ++i) {
                        float hi = c.val[i] * _tile_size, lo = hi - _tile_size;
                        if (d[i] + d[3] < lo - 0.5f || d[i] - d[3] > hi + 0.5f) {
                            apart = true;
                        }
                    }
                    if (!apart) {
                        hit = true;
                        break;
                    }
                }
            }
            if (hit) {
                patches.find(c)->second.calculated = false;
            }
        }
        occluder_generation = g_grass_occluders_generation;
    }

    const Model& model = Models::Instance()->GetModel(detail_model_id);
    if (Graphics::Instance()->config_.detail_objects()) {
        PROFILER_ZONE(g_profiler_ctx, "Grass build selection");
        int bounds[6];
        bounds[0] = max(bounding_box[0], cam_ti.val[0] - _tile_radius);
        bounds[1] = min(bounding_box[1], cam_ti.val[0] + _tile_radius);
        bounds[2] = max(bounding_box[2], cam_ti.val[1] - _tile_radius);
        bounds[3] = min(bounding_box[3], cam_ti.val[1] + _tile_radius);
        bounds[4] = max(bounding_box[4], cam_ti.val[2] - _tile_radius);
        bounds[5] = min(bounding_box[5], cam_ti.val[2] + _tile_radius);

        const size_t first = work.patches.size();
        bool queued = false;
        auto prepare = [&](const TriInt& ti, DOPatch& patch) {
            const vec3 center((ti.val[0] - 0.5f) * _tile_size, (ti.val[1] - 0.5f) * _tile_size, (ti.val[2] - 0.5f) * _tile_size);
            const float need = GrassKeep(max(0.0f, distance(center, cam_pos) - _tile_size * 0.87f), near_dist, merged_patch);
            if (!patch.calculated || g_detail_objects_reduced_dirty || need > patch.keep) {
                const bool close_by = distance(center, cam_pos) < near_dist + _tile_size * 1.5f;
                if (close_by || g_detail_objects_reduced_dirty || work.BuildTimeLeft()) {
                    const float keep = min(1.0f, need * 2.0f);  // room to spare on the way in
                    if (work.wave_size > 1) {
                        queued = true;
                        auto& build = work.builds[work.count++];
                        build.tile = {ti, &patch};
                        build.keep = keep;
                        // Reserve this position now, even for a previously empty patch.
                        work.patches.push_back(&patch);
                        const int limit = close_by || g_detail_objects_reduced_dirty ? work.wave_size : std::min(work.wave_size, 4);
                        if (work.count >= limit) work.Flush(*this, transform, model);
                        return;
                    }
                    patch.keep = keep;
                    CalcPatchInstances(ti, patch, transform);
                }
            }
            if (!patch.detail_instances.empty()) work.patches.push_back(&patch);
        };
        if (work.parallel) {
            auto it = std::lower_bound(tiles.begin(), tiles.end(), bounds[0],
                                       [](const Tile& t, int x) { return t.coords.val[0] < x; });
            for (; it != tiles.end() && it->coords.val[0] <= bounds[1]; ++it) {
                const int* v = it->coords.val;
                if (v[1] >= bounds[2] && v[1] <= bounds[3] && v[2] >= bounds[4] && v[2] <= bounds[5])
                    prepare(it->coords, *it->patch);
            }
            if (queued) {
                if (work.count) work.Flush(*this, transform, model);
                auto& list = work.patches;
                list.erase(std::remove_if(list.begin() + first, list.end(),
                                          [](const DOPatch* p) { return p->detail_instances.empty(); }), list.end());
            }
        }
        if (!work.parallel || work.check) {
            if (work.check) {
                work.reference.emplace_back();
                work.reference.back().layer = this;
            }
            for (int i = bounds[0]; i <= bounds[1]; ++i) {
                for (int j = bounds[2]; j <= bounds[3]; ++j) {
                    for (int k = bounds[4]; k <= bounds[5]; ++k) {
                        auto it = patches.find(TriInt(i, j, k));
                        if (it == patches.end()) continue;
                        if (work.check) {
                            Work::Pick(cam, it->second, is_plant, merged_patch, near_dist, temp_view_dist, model.bounding_sphere_radius, work.reference.back());
                        } else {
                            prepare(it->first, it->second);
                        }
                    }
                }
            }
        }
        const size_t last = work.patches.size();
        // (Overgrowth Online: the nearest tiles first: what is behind near grass is then thrown away before it is lit)
        size_t plain_at = last;
        if (work.parallel && !work.check) {
            static thread_local std::vector<std::pair<float, DOPatch*>> by_distance;
            by_distance.clear();
            for (size_t i = first; i < last; ++i) {
                by_distance.push_back({distance(work.patches[i]->sphere_center, cam_pos) - work.patches[i]->sphere_radius, work.patches[i]});
            }
            std::sort(by_distance.begin(), by_distance.end());
            const float plain_from = GrassPlainFrom();
            for (size_t i = first; i < last; ++i) {
                work.patches[i] = by_distance[i - first].second;
                if (plain_at == last && by_distance[i - first].first > plain_from) plain_at = i;
            }
        }
        if (!work.parallel || last - first <= 4) {
            static thread_local Work::Output out;
            out.instances.swap(draw_detail_instances);
            out.transforms.swap(draw_detail_instance_transforms);
            draw_plain_from = 0;
            for (size_t i = first; i < last; ++i) {
                Work::Pick(cam, *work.patches[i], is_plant, merged_patch, near_dist, temp_view_dist, model.bounding_sphere_radius, out);
                if (i < plain_at) draw_plain_from = out.instances.size();
            }
            out.instances.swap(draw_detail_instances);
            out.transforms.swap(draw_detail_instance_transforms);
            if (FrameTimers::g_on && is_plant) {
                FrameTimers::workload.grass_tiles += last - first;
                FrameTimers::workload.grass_instances += draw_detail_instances.size();
            }
        } else {
            for (size_t i = first; i < last; i += 16) {
                if (work.outputs.size() == work.tasks.size()) work.outputs.emplace_back();
                work.outputs[work.tasks.size()].layer = this;
                work.tasks.push_back({i, std::min(i + 16, last), plain_at, is_plant, merged_patch, near_dist, temp_view_dist, model.bounding_sphere_radius});
            }
        }
        g_detail_objects_reduced_dirty = false;
    }

    // (ten times a second, not every frame: a third of a millisecond)
    float cur_time = game_timer.game_time;
    if (cur_time >= evicted_time && cur_time < evicted_time + 0.1f) {
        return;
    }
    // (each layer in its own frame)
    evicted_time = evicted_time < 0.0f ? cur_time - 0.1f * (float)(((uintptr_t)this >> 6) % 16) / 16.0f : cur_time;
    PROFILER_ZONE(g_profiler_ctx, "Grass eviction");
    CalculatedPatchesSet::iterator cpi;
    for (cpi = calculated_patches.begin(); cpi != calculated_patches.end();) {
        const TriInt& coords = (*cpi).coords;
        if ((coords.val[0] < cam_ti.val[0] - _tile_radius ||
             coords.val[1] < cam_ti.val[1] - _tile_radius ||
             coords.val[2] < cam_ti.val[2] - _tile_radius ||
             coords.val[0] > cam_ti.val[0] + _tile_radius ||
             coords.val[1] > cam_ti.val[1] + _tile_radius ||
             coords.val[2] > cam_ti.val[2] + _tile_radius) &&
            ((*cpi).last_used_time < cur_time - 0.2f ||
             (*cpi).last_used_time > cur_time)) {
            ClearPatch(patches.find(coords)->second);
            calculated_patches.erase(cpi++);
        } else {
            (*cpi).last_used_time = cur_time;
            ++cpi;
        }
    }
}

bool DetailObjectSurface::writes_motion = false;

void DetailObjectSurface::WriteMotion(bool on) {
    Graphics* graphics = Graphics::Instance();
    const int most = graphics->CurrentRenderTarget().num_color;
    if (on ? !(Temporal::InScene() && most >= 3) : !writes_motion) {
        return;
    }
    const int usual = std::min(most, graphics->opaque_draw_count);
    graphics->SetDrawBuffers(on ? std::max(usual, 3) : usual);
    writes_motion = on;
}

void DetailObjectSurface::Draw(const mat4& transform, DetailObjectShaderType shader_type, vec3 color_tint, const TextureRef& light_cube, LightProbeCollection* light_probe_collection, SceneGraph* scenegraph_, bool depth_only) {
    if (g_debug_runtime_disable_detail_object_surface_draw) {
        return;
    }
    if (depth_only && RtLeftOut()) {
        // (the RT prepass: these thin blades sway off the still ones the rays meet, their pixels
        // were lit as noisy ground, a quarter darker than past rt_grass_range, user 12-19. Out of
        // the prepass they take their ground's light, near as far; the rays meet them all the
        // same, for their shadow on the ground and in reflections, but as things apart that no
        // pixel is taken for: VkRt::Surface::loose)
        return;
    }

    PROFILER_GPU_ZONE(g_profiler_ctx, "Draw detail object surface");
    Shaders* shaders = Shaders::Instance();
    Graphics* graphics = Graphics::Instance();
    Camera* cam = ActiveCameras::Get();

    if (!bm.created) {
        bm.Create(Models::Instance()->GetModel(detail_model_id), is_plant);
    }
    batch.Dispose();

    batch.gl_state.depth_test = true;
    batch.gl_state.cull_face = !double_sided;
    batch.gl_state.depth_write = true;
    batch.gl_state.blend = false;

    batch.AddUniformFloat("fade", 0.0f);
    batch.AddUniformFloat("height", bm.height);
    {
        float near_dist, far_dist;
        DrawDistances(near_dist, far_dist);
        batch.AddUniformFloat("max_distance", far_dist);
        batch.AddUniformFloat("near_distance", near_dist);  // (plants: thinned, drawn wider past it)
        batch.AddUniformFloat("grass_patch", merged_patch ? 1.0f : 0.0f);
    }
    batch.AddUniformFloat("overbright", overbright);
    batch.AddUniformVec3("color_tint", color_tint);
    batch.AddUniformFloat("haze_mult", scenegraph_->haze_mult);
    batch.AddUniformFloat("tint_weight", tint_weight);
    batch.AddUniformFloat("leafy", leafy ? 1.0f : 0.0f);

    const int kShaderStrSize = 1024;
    char buf[2][kShaderStrSize];
    char* shader_str[2] = {buf[0], buf[1]};
    FormatString(shader_str[0], kShaderStrSize, "envobject #DETAIL_OBJECT");

    if (shader_type == TERRAIN) {
        FormatString(shader_str[1], kShaderStrSize, "%s #TERRAIN", shader_str[0]);
        std::swap(shader_str[0], shader_str[1]);
    }
    if (ofr->shader_name == "plant" || ofr->shader_name == "envobject #TANGENT #ALPHA #PLANT") {
        FormatString(shader_str[1], kShaderStrSize, "%s #PLANT", shader_str[0]);
        std::swap(shader_str[0], shader_str[1]);
    }
    for (const char* colour : {"yellow", "white", "pink"}) {  // (Overgrowth Online: the generated landscapes' flowers, EnsureForestTrees)
        if (ofr->path_.find(std::string("/flower_") + colour + ".") != std::string::npos) {
            FormatString(shader_str[1], kShaderStrSize, "%s #FLOWER_%s", shader_str[0], *colour == 'y' ? "YELLOW" : *colour == 'w' ? "WHITE" : "PINK");
            std::swap(shader_str[0], shader_str[1]);
        }
    }
    if (ofr->path_.find("/fallen_leaves.") != std::string::npos) {
        FormatString(shader_str[1], kShaderStrSize, "%s #FALLEN_LEAVES", shader_str[0]);
        std::swap(shader_str[0], shader_str[1]);
    }
    if (ofr->shader_name == "plant_less_movement") {
        FormatString(shader_str[1], kShaderStrSize, "%s #PLANT #LESS_PLANT_MOVEMENT", shader_str[0]);
        std::swap(shader_str[0], shader_str[1]);
    }

    if (!Graphics::Instance()->config_.detail_object_decals()) {
        FormatString(shader_str[1], kShaderStrSize, "%s %s", shader_str[0], "#NO_DECALS");
        std::swap(shader_str[0], shader_str[1]);
    }
    if (!Graphics::Instance()->config_.detail_object_shadows()) {
        FormatString(shader_str[1], kShaderStrSize, "%s %s", shader_str[0], "#NO_DETAIL_OBJECT_SHADOWS");
        std::swap(shader_str[0], shader_str[1]);
    }

    const bool motion = writes_motion && !depth_only;
    FormatString(shader_str[1], kShaderStrSize, "%s %s", shader_str[0], motion ? Temporal::MotionSuffix(global_shader_suffix).c_str() : global_shader_suffix);
    std::swap(shader_str[0], shader_str[1]);
    if (depth_only) {
        FormatString(shader_str[1], kShaderStrSize, "%s #DEPTH_ONLY", shader_str[0]);
        std::swap(shader_str[0], shader_str[1]);
    }

    batch.shader_id = shaders->returnProgram(shader_str[0]);
    batch.use_cam_pos = true;
    batch.use_light = true;

    bool transparent = shaders->IsProgramTransparent(batch.shader_id);
    if (transparent) {
        batch.use_time = true;
    }

    if (ofr->clamp_texture) {
        Textures::Instance()->setWrap(GL_CLAMP_TO_EDGE);
    } else {
        Textures::Instance()->setWrap(GL_REPEAT);
    }
    batch.texture_ref[0] = ofr->color_map_texture->GetTextureRef();
    batch.texture_ref[1] = ofr->normal_map_texture->GetTextureRef();
    batch.texture_ref[2] = light_cube;
    if (g_simple_shadows || !g_level_shadows) {
        batch.texture_ref[4] = graphics->static_shadow_depth_ref;
    } else {
        batch.texture_ref[4] = graphics->cascade_shadow_depth_ref;
    }

    if (!ofr->translucency_map.empty()) {
        batch.texture_ref[5] = ofr->translucency_map_texture->GetTextureRef();
    }
    if (g_pbr_level) {
        vec4 material = is_plant ? vec4(0.60f, 0.0f, 0.032f, 0.0f) : PbrFromMaterial(ofr->material_path);
        if (ofr->pbr_map_texture.valid()) {
            material[3] = 1.0f;
            batch.texture_ref[TEX_PBR] = ofr->pbr_map_texture->GetTextureRef();
        }
        batch.AddUniformVec4("pbr_material", material);
    }
    batch.texture_ref[6] = base_color_ref->GetTextureRef();
    batch.texture_ref[7] = base_normal_ref->GetTextureRef();
    if (transparent) {
        batch.transparent = true;
    }
    batch.AddUniformVec3("avg_color", vec3(ofr->avg_color_srgb[0] / 255.0f,
                                           ofr->avg_color_srgb[1] / 255.0f,
                                           ofr->avg_color_srgb[2] / 255.0f));

    if (!graphics->config_.detail_objects()) {
        return;
    }

    CHECK_GL_ERROR();
    batch.SetStartState();

    Textures::Instance()->bindTexture(graphics->screen_depth_tex, 18);

    // Overgrowth Online: the decal atlas is never bound for detail objects; their
    // decal sampler always read unit 0 (their own colour map), which is how grass
    // over path and blood decals has always looked. Samplers get their own unit at
    // link now (an empty one here: grass went dark), so the colour map is bound at
    // the decal unit too. (Pointing the sampler at unit 0 instead did nothing on
    // Vulkan, where a sampler's unit is fixed: rocks under decals were black)
    Textures::Instance()->bindTexture(batch.texture_ref[0], TEX_DECAL_COLOR);
    if (light_probe_collection->light_probe_texture_buffer.valid()) {
        shaders->SetUniformInt("num_tetrahedra", light_probe_collection->ShaderNumTetrahedra());
        shaders->SetUniformInt("num_light_probes", light_probe_collection->ShaderNumLightProbes());
        shaders->SetUniformInt(shaders->GetTexUniform(TEX_AMBIENT_COLOR_BUFFER), TEX_AMBIENT_COLOR_BUFFER);
    }

    scenegraph_->BindLights(batch.shader_id);

    CHECK_GL_ERROR();
    std::vector<mat4> shadow_matrix;
    shadow_matrix.resize(4);
    for (int i = 0; i < 4; ++i) {
        shadow_matrix[i] = cam->biasMatrix * graphics->cascade_shadow_mat[i];
    }
    if (g_simple_shadows || !g_level_shadows) {
        shadow_matrix[3] = cam->biasMatrix * graphics->simple_shadow_mat;
    }
    shaders->SetUniformMat4("projection_view_mat", cam->GetProjMatrix() * cam->GetViewMatrix());
    shaders->SetUniformMat4Array("shadow_matrix", shadow_matrix);
    if (motion) {
        shaders->SetUniformMat4("taa_view_proj", Temporal::ViewProj());
        shaders->SetUniformMat4("taa_prev_view_proj", Temporal::PrevViewProj());
        Weather::SetWindBefore(shaders);
    }
    {
        shaders->SetUniformVec4("grass_meadow", Weather::Meadow());
        const SnowGround& snow = scenegraph_->sky->snow;
        const float buried = grows == Weather::kReeds ? 0.3f : 1.0f;  // (what stands as high as a man isn't under the snow)
        shaders->SetUniformVec2("grass_winter", vec2(Weather::Now().look * buried, snow.Lies() ? Weather::Now().deep * buried : 0.0f));
        shaders->SetUniformFloat("grass_stands", Stands());
        shaders->SetUniformVec4("snow_grass", vec4(snow.Map()[2], snow.Lies() ? snow.Now()[1] * buried : 0.0f, cam->GetPos()[0], cam->GetPos()[2]));
    }

    static const int kNumAttribs = 6;
    static const char* attrib_labels[] = {
        "vertex_attrib", "tex_coord_attrib", "tangent_attrib", "bitangent_attrib", "normal_attrib", "blade_root_attrib"};
    static const int attrib_offset[] = {
        0, 12, 6, 9, 3, 14};
    static const int attrib_size[] = {
        3, 2, 3, 3, 3, 2};

    CHECK_GL_ERROR();

    // Overgrowth Online (GL 4.6 stage 2.4): the batch's interleaved vertices
    static VertexLayout layout;
    if (layout.Count() == 0) {
        for (int i = 0; i < kNumAttribs; ++i) {
            layout.Add(attrib_labels[i], 0, attrib_size[i], GL_FLOAT, GL_FALSE, sizeof(GLfloat) * attrib_offset[i]);
        }
    }
    int shader_id = shaders->bound_program;
    {
        GLuint buffers[kNumAttribs];
        GLintptr offsets[kNumAttribs];
        GLsizei strides[kNumAttribs];
        for (int i = 0; i < kNumAttribs; ++i) {
            buffers[i] = bm.vboc.id();
            offsets[i] = 0;
            strides[i] = sizeof(BatchVertex);
        }
        graphics->BeginVertexLayout(layout, shader_id, bm.vboc.valid() ? (1u << kNumAttribs) - 1 : 0, buffers, offsets, strides, bm.vboc_el.id());
    }
    CHECK_GL_ERROR();
    shaders->SetUniformMat4("model_mat", transform);
    CHECK_GL_ERROR();
    shaders->SetUniformMat3("normal_matrix", mat3(transform.GetInverseTranspose()));

    CHECK_GL_ERROR();

    int instance_block_index = shaders->GetUBOBindIndex(batch.shader_id, "InstanceInfo");
    if ((unsigned)instance_block_index != GL_INVALID_INDEX) {
        const GLchar* names[] = {
            "transforms[0]",
            "texcoords2[0]",
            // These long names were necessary on a Mac OS 10.7 ATI card
            "InstanceInfo.transforms[0]",
            "InstanceInfo.texcoords2[0]",
        };

        GLuint indices[2];
        for (int i = 0; i < 2; ++i) {
            indices[i] = shaders->returnShaderVariableIndex(names[i], shader_id);
            if (indices[i] == GL_INVALID_INDEX) {
                indices[i] = shaders->returnShaderVariableIndex(names[i + 2], shader_id);
            }
        }
        GLint offset[2];
        for (int i = 0; i < 2; ++i) {
            if (indices[i] != GL_INVALID_INDEX) {
                offset[i] = shaders->returnShaderVariableOffset(indices[i], shader_id);
            }
        }
        GLint block_size = shaders->returnShaderBlockSize(instance_block_index, shader_id);

        static GLubyte blockBuffer[131072];  // Big enough for 8x the OpenGL guaranteed minimum size. Max supported by shader flags currently. 16x or higher could be added if new platforms end up having > 128k frequently

        static UniformRingBuffer detail_object_instance_buffer;
        if (detail_object_instance_buffer.gl_id == -1) {
            detail_object_instance_buffer.Create(2 * 1024 * 1024);
        }

        mat4* transforms = (mat4*)((uintptr_t)blockBuffer + offset[0]);
        vec4* texcoords2 = (vec4*)((uintptr_t)blockBuffer + offset[1]);

        static int ubo_batch_size_multiplier = 1;
        static GLint max_ubo_size = -1;
        if (max_ubo_size == -1) {
            max_ubo_size = graphics->MaxUniformBlockSize();

            if (max_ubo_size >= 131072) {
                ubo_batch_size_multiplier = 8;
            } else if (max_ubo_size >= 65536) {
                ubo_batch_size_multiplier = 4;
            } else if (max_ubo_size >= 32768) {
                ubo_batch_size_multiplier = 2;
            }
        }

        int vertex_version_major, vertex_version_minor, fragment_version_major, fragment_version_minor;
        shaders->GetProgramOvergrowthVersion(shader_id, vertex_version_major, vertex_version_minor, fragment_version_major, fragment_version_minor);
        bool shader_is_v1_5_or_greater = vertex_version_major >= 1 && vertex_version_minor >= 5 && fragment_version_major >= 1 && fragment_version_minor >= 5;

        int kBatchSize = 200 * (shader_is_v1_5_or_greater && !g_ubo_batch_multiplier_force_1x ? ubo_batch_size_multiplier : 1);

        // (Overgrowth Online RT: the depth prepass draws only the blades in the RT scene,
        // within rt_grass_range: those the rays start from. Every blade on screen cost as
        // much again as the colour pass's grass; past the range the colour pass reads the
        // ground's light behind them, as before)
        const std::vector<DetailInstance>* draw_instances = &draw_detail_instances;
        const std::vector<mat4>* draw_transforms = &draw_detail_instance_transforms;
        static std::vector<DetailInstance> near_instances;
        static std::vector<mat4> near_transforms;
        size_t plain_at = draw_plain_from;
        if (depth_only && draw_detail_instances.size() == draw_detail_instance_transforms.size()) {
            plain_at = 0;
            const float range = Raytrace::GrassRange();
            const vec3 cam_pos = cam->GetPos();
            near_instances.clear();
            near_transforms.clear();
            for (size_t i = 0; i < draw_detail_instance_transforms.size(); ++i) {
                const mat4& t = draw_detail_instance_transforms[i];
                if (distance_squared(vec3(t.entries[12], t.entries[13], t.entries[14]), cam_pos) <= range * range) {
                    near_instances.push_back(draw_detail_instances[i]);
                    near_transforms.push_back(t);
                    plain_at += i < draw_plain_from;
                }
            }
            draw_instances = &near_instances;
            draw_transforms = &near_transforms;
        }
        {
            PROFILER_ZONE(g_profiler_ctx, "Issue draw calls");
            const int all = (int)draw_instances->size();
            const int plain_from = !bm.plain_num_faces ? all : min(all, (int)plain_at);  // (the same in every pass)
            for (int i = 0, to_draw; i < all; i += to_draw) {
                const bool plain = i >= plain_from;
                to_draw = min(kBatchSize, (plain ? all : plain_from) - i);
                if (plain && batch.gl_state.cull_face) {
                    batch.gl_state.cull_face = false;  // (one side of a card is drawn for both)
                    graphics->setGLState(batch.gl_state);
                }
                if (indices[0] != GL_INVALID_INDEX) {
                    memcpy(&transforms[0], &(*draw_transforms)[i], to_draw * sizeof(mat4));
                }
                if (indices[1] != GL_INVALID_INDEX) {
                    memcpy(&texcoords2[0], &(*draw_instances)[i], to_draw * sizeof(vec4));
                }

                // Copying over the whole block because fields aren't contiguous (struct of arrays), so at best can only save the final field's gap until the end of the buffer
                detail_object_instance_buffer.Fill(block_size, blockBuffer);
                // (Overgrowth Online stage 5.0: InstanceInfo gets UBO_INSTANCE_INFO at link)
                graphics->BindUniformRing(UBO_INSTANCE_INFO, detail_object_instance_buffer);

                CHECK_GL_ERROR();
                graphics->DrawElementsInstanced(GL_TRIANGLES, plain ? bm.plain_num_faces : bm.instance_num_faces, GL_UNSIGNED_INT,
                                                (const void*)(plain ? bm.instance_num_faces * sizeof(GLuint) : 0), to_draw);
                CHECK_GL_ERROR();
                ++num_detail_object_draw_calls;
            }
        }
    }

    graphics->EndVertexLayout();
    graphics->ResetVertexAttribArrays();

    CHECK_GL_ERROR();

    batch.SetEndState();
    CHECK_GL_ERROR();
}

vec4 DetailObjectSurface::AverageColor() const {
    return vec4(ofr->avg_color_srgb[0] / 255.0f, ofr->avg_color_srgb[1] / 255.0f, ofr->avg_color_srgb[2] / 255.0f, tint_weight);
}

TextureRef DetailObjectSurface::ColorTexture() const {
    if (!ofr.valid() || !ofr->color_map_texture.valid()) {
        return TextureRef();
    }
    return ofr->color_map_texture->GetTextureRef();
}

void DetailObjectSurface::SetBaseTextures(const TextureAssetRef& color_ref,
                                          const TextureAssetRef& normal_ref) {
    base_color_ref = color_ref;
    base_normal_ref = normal_ref;
}

TriInt DetailObjectSurface::GetTriInt(const vec3& pos) {
    TriInt ti((int)ceil(pos[0] / _tile_size),
              (int)ceil(pos[1] / _tile_size),
              (int)ceil(pos[2] / _tile_size));
    return ti;
}

// Keep the original draw sequence (including argument evaluation order) and
// triangle cursor for both paths. The layer, patch geometry and sampler are
// immutable for the duration of the synchronous jobs.
template <typename Covered, typename Emit>
void DetailObjectSurface::GenerateGrass(const TriInt& coords, const DOPatch& patch, const mat4& transform, float keep,
                                        const ImageSampler& sampler, bool reduced, const Covered& covered, const Emit& emit) const {
    // Overgrowth Online: the patch's own random numbers, seeded from where it is:
    // the same grass on every load and every player's screen. The global rand()
    // made it differ with everything drawn before it (screenshot comparisons)
    uint32_t seed = 2166136261u;
    const vec3 origin = transform.GetTranslationPart();
    const int32_t parts[6] = {coords.val[0], coords.val[1], coords.val[2], (int32_t)floorf(origin[0] * 100.0f),
                              (int32_t)floorf(origin[1] * 100.0f), (int32_t)floorf(origin[2] * 100.0f)};
    for (int32_t part : parts) {
        seed = (seed ^ (uint32_t)part) * 16777619u;
    }
    std::minstd_rand rng(seed % 2147483646u + 1u);
    auto Random = [&rng](float lo, float hi) {
        return lo == hi ? lo : lo + (hi - lo) * (float)(double(rng() - rng.min()) / double(rng.max() - rng.min()));
    };
    int index = 0;
    vec3 verts[3];
    vec3 normals[3];
    vec2 tex_coords[3];
    vec2 tex_coords2[3];
    for (unsigned i = 0; i < patch.tris.size(); ++i) {
        double int_part;
        float float_part = (float)modf(triangle_area[patch.tris[i]] * density, &int_part);
        int num_dots = int(int_part) + (Random(0.0f, 1.0f) < float_part);
        if (num_dots == 0) {
            continue;
        }
        if (reduced && i % 2 == 0) {
            continue;
        }
        // face_index = patch.tris[i]*3;
        for (unsigned j = 0; j < 3; ++j) {
            verts[j] = patch.verts[index];
            normals[j] = patch.normals[index];
            tex_coords[j] = patch.tex_coords[index];
            tex_coords2[j] = patch.tex_coords2[index];
            ++index;
        }
        for (int j = 0; j < num_dots; ++j) {
            vec2 coord(Random(0.0f, 1.0f),
                       Random(0.0f, 1.0f));
            if (coord[0] + coord[1] > 1) {
                std::swap(coord[0], coord[1]);
                coord[0] = 1.0f - coord[0];
                coord[1] = 1.0f - coord[1];
            }
            while (coord[0] + coord[1] > 1) {
                coord[0] = Random(0.0f, 1.0f);
                coord[1] = Random(0.0f, 1.0f);
            }
            // (Overgrowth Online: all of a blade's random numbers first, so a tile made with a
            // share of its blades has the same ones as when made whole)
            const float grass_val = Random(0.0f, 1.0f);
            const vec3 rand_angles(Random(-jitter_degrees, jitter_degrees), Random(0.0f, 360.0f), Random(-jitter_degrees, jitter_degrees));
            const float scale_val = Random(min_scale, max_scale);
            const float embed_val = Random(min_embed, max_embed);
            const float rank = Random(0.0f, 1.0f);
            if (rank >= keep) {
                continue;
            }
            vec2 tex_coord;
            tex_coord = (tex_coords[0] + (tex_coords[1] - tex_coords[0]) * coord[0] + (tex_coords[2] - tex_coords[0]) * coord[1]);
            vec4 color = sampler.GetInterpolatedColorUV(tex_coord[0], tex_coord[1]);
            if (color[0] <= grass_val) {
                continue;
            }
            vec3 pos = (verts[0] + (verts[1] - verts[0]) * coord[0] + (verts[2] - verts[0]) * coord[1]);  /// 3.0f;
            vec3 normal = (normals[0] + (normals[1] - normals[0]) * coord[0] + (normals[2] - normals[0]) * coord[1]);
            if (covered(pos)) {
                continue;
            }
            // pos[1] -= (1.0f - normal[1]) * bm.height;
            quaternion rand_rot(true, rand_angles);
            mat4 matrix = Mat4FromQuaternion(rand_rot);
            if (normal_conform > 0.0f) {
                mat4 normal_conform_mat;
                vec3 x_axis = normalize(cross(normal, vec3(0.0f, 0.0f, 1.0f)));
                vec3 z_axis = normalize(cross(x_axis, normal));
                normal_conform_mat.SetColumn(0, x_axis);
                normal_conform_mat.SetColumn(1, normal);
                normal_conform_mat.SetColumn(2, z_axis);
                quaternion normal_conform_quat = QuaternionFromMat4(normal_conform_mat);
                normal_conform_quat = normal_conform_quat * normal_conform;
                normal_conform_mat = Mat4FromQuaternion(normal_conform_quat);
                matrix = normal_conform_mat * matrix;
            }
            mat4 scale_matrix;
            scale_matrix.SetUniformScale(scale_val);
            matrix = scale_matrix * matrix;
            matrix.SetTranslationPart(pos);
            // vec2 tex_coord2 = (tex_coords2[0] + (tex_coords2[1]-tex_coords2[0])*coord[0] + (tex_coords2[2]-tex_coords2[0])*coord[1]);  // Not setting this because it's currently not used in drawing
            DetailInstance di;
            // (levels give down to -0.2, which always drew as 0; below 0 now means dissolved: those
            // patches had up to a fifth of their pixels missing, black dots under RT GI, user 12-19)
            di.embed = max(0.0f, embed_val);
            di.tex_coord0 = tex_coord;
            di.height_scale = scale_val;
            TriInt ti = GetTriInt(pos);
            if (ti == coords) {
                emit(di, matrix, rank);
            }
        }
    }
}

static void ClearGrassInstances(DOPatch& patch) {
    patch.detail_instances.clear();
    patch.detail_instance_transforms.clear();
    patch.detail_instance_origins_x.clear();
    patch.detail_instance_origins_y.clear();
    patch.detail_instance_origins_z.clear();
    patch.detail_instance_rank.clear();
}

static void AppendGrass(DOPatch& patch, const DetailInstance& instance, const mat4& matrix, float rank, const vec4& origin) {
    patch.detail_instances.push_back(instance);
    patch.detail_instance_transforms.push_back(matrix);
#if defined(USE_SSE)
    vec4 center = Mat4Vec4SimdMul(matrix, origin);
#else
    vec3 center = matrix * origin.xyz();
#endif
    patch.detail_instance_origins_x.push_back(center.x());
    patch.detail_instance_origins_y.push_back(center.y());
    patch.detail_instance_origins_z.push_back(center.z());
    patch.detail_instance_rank.push_back(rank);
}

static void GrassBounds(DOPatch& patch) {
    if (!patch.detail_instance_transforms.empty()) {
        vec3 sphere_center;
        for (auto& detail_instance_transform : patch.detail_instance_transforms) {
            sphere_center += detail_instance_transform.GetTranslationPart();
        }
        sphere_center /= (float)patch.detail_instance_transforms.size();
        float least_distance = distance_squared(sphere_center, patch.detail_instance_transforms[0].GetTranslationPart());
        for (auto& detail_instance_transform : patch.detail_instance_transforms) {
            least_distance = max(least_distance,
                                 distance_squared(sphere_center, detail_instance_transform.GetTranslationPart()));
        }
        patch.sphere_center = sphere_center;
        patch.sphere_radius = sqrtf(least_distance);
    }
}

void DetailObjectSurface::CommitGrass(const TriInt& coords, DOPatch& patch) {
    patch.calculated = true;
    CalculatedPatch cp;
    cp.coords = coords;
    cp.last_used_time = game_timer.game_time;
    calculated_patches.insert(cp);
}

void DetailObjectSurface::Work::Serial(const DetailObjectSurface& layer, const TriInt& coords, const DOPatch& source, float keep,
                                       const mat4& transform, const vec4& origin, DOPatch& result) {
    PROFILER_ZONE(g_profiler_ctx, "Grass candidate generation");
    ClearGrassInstances(result);
    static thread_local std::vector<const GrassOccluder*> near_props;
    EnsureGrassOccluders();
    GrassOccludersNear(source.verts, g_grass_occluders, near_props);
    layer.GenerateGrass(coords, source, transform, keep, *layer.weight_map, g_detail_objects_reduced,
                        [](const vec3& pos) { return !near_props.empty() && GrassCovered(pos, near_props); },
                        [&](const DetailInstance& di, const mat4& matrix, float rank) {
                            AppendGrass(result, di, matrix, rank, origin);
                        });
    GrassBounds(result);
}

void DetailObjectSurface::CalcPatchInstances(const TriInt& coords, DOPatch& patch, mat4 transform) {
    PROFILER_ZONE(g_profiler_ctx, "CalcPatchInstances");
    const Model& model = Models::Instance()->GetModel(detail_model_id);
    Work::Serial(*this, coords, patch, patch.keep, transform, vec4(model.bounding_sphere_origin), patch);
    CommitGrass(coords, patch);
}

template <typename T>
static bool SameGrassBytes(const std::vector<T>& a, const std::vector<T>& b) {
    return a.size() == b.size() && (a.empty() || !memcmp(a.data(), b.data(), a.size() * sizeof(T)));
}

static bool SameGrassPatch(const DOPatch& a, const DOPatch& b) {
    return SameGrassBytes(a.detail_instances, b.detail_instances) &&
           SameGrassBytes(a.detail_instance_transforms, b.detail_instance_transforms) &&
           SameGrassBytes(a.detail_instance_origins_x, b.detail_instance_origins_x) &&
           SameGrassBytes(a.detail_instance_origins_y, b.detail_instance_origins_y) &&
           SameGrassBytes(a.detail_instance_origins_z, b.detail_instance_origins_z) &&
           SameGrassBytes(a.detail_instance_rank, b.detail_instance_rank) &&
           (a.detail_instances.empty() || (!memcmp(&a.sphere_center, &b.sphere_center, sizeof(vec3)) && a.sphere_radius == b.sphere_radius));
}

void DetailObjectSurface::Work::Flush(DetailObjectSurface& layer, const mat4& transform, const Model& model) {
    if (count == 1) {
        auto& b = builds[0];
        b.tile.patch->keep = b.keep;
        layer.CalcPatchInstances(b.tile.coords, *b.tile.patch, transform);
        count = 0;
        return;
    }
    // The layer's owning ref pins the pixels. Freeze the occluder list through
    // the join. Jobs only compare copied bounds, never dereference scene objects.
    const ImageSampler& sampler = *layer.weight_map;
    const vec4 origin(model.bounding_sphere_origin);
    const bool reduced = g_detail_objects_reduced;
    EnsureGrassOccluders();
    const auto& occluders = g_grass_occluders;

    {
        PROFILER_ZONE(g_profiler_ctx, "Grass candidate generation");
        Jobs::ParallelFor(Jobs::JobCategory::Grass, count, 1, [&](int begin, int end) {
            for (int i = begin; i < end; ++i) {
                Build& b = builds[i];
                GrassOccludersNear(b.tile.patch->verts, occluders, b.near_props);
                ClearGrassInstances(b.result);
                b.candidates.clear();
                const bool direct = b.near_props.empty();
                layer.GenerateGrass(b.tile.coords, *b.tile.patch, transform, b.keep, sampler, reduced,
                                    [](const vec3&) { return false; },
                                    [&](const DetailInstance& di, const mat4& matrix, float rank) {
                                        if (direct) AppendGrass(b.result, di, matrix, rank, origin);
                                        else b.candidates.push_back({di, matrix, rank, false});
                                    });
                if (direct) GrassBounds(b.result);
            }
        });
    }
    bool finish = false;
    {
        PROFILER_ZONE(g_profiler_ctx, "Resolve grass coverage");
        for (int i = 0; i < count; ++i) {
            Build& b = builds[i];
            if (!b.candidates.empty()) finish = true;
            for (auto& c : b.candidates)
                c.covered = GrassCovered(c.matrix.GetTranslationPart(), b.near_props);
        }
    }
    if (finish) {
        PROFILER_ZONE(g_profiler_ctx, "Finish grass patches");
        Jobs::ParallelFor(Jobs::JobCategory::Grass, count, 1, [&](int begin, int end) {
            for (int i = begin; i < end; ++i) {
                Build& b = builds[i];
                if (b.candidates.empty()) continue;
                for (const auto& c : b.candidates)
                    if (!c.covered) AppendGrass(b.result, c.instance, c.matrix, c.rank, origin);
                GrassBounds(b.result);
            }
        });
    }
    PROFILER_ZONE(g_profiler_ctx, "Grass patch commit");
    for (int i = 0; i < count; ++i) {
        Build& b = builds[i];
        DOPatch& patch = *b.tile.patch;
        DOPatch& result = b.result;
        if (check) {
            // Replay exactly the admitted requests, independent of clock drift.
            static thread_local DOPatch ref;
            Serial(layer, b.tile.coords, patch, b.keep, transform, origin, ref);
            if (!SameGrassPatch(result, ref)) {
                const int* c = b.tile.coords.val;
                LOGE << "cull_check grass build " << layer.ofr->path_ << " at " << c[0] << "," << c[1] << "," << c[2] << std::endl;
            }
        }
        patch.keep = b.keep;
        patch.detail_instances.swap(result.detail_instances);
        patch.detail_instance_transforms.swap(result.detail_instance_transforms);
        patch.detail_instance_origins_x.swap(result.detail_instance_origins_x);
        patch.detail_instance_origins_y.swap(result.detail_instance_origins_y);
        patch.detail_instance_origins_z.swap(result.detail_instance_origins_z);
        patch.detail_instance_rank.swap(result.detail_instance_rank);
        if (!patch.detail_instances.empty()) {
            patch.sphere_center = result.sphere_center;
            patch.sphere_radius = result.sphere_radius;
        }
        layer.CommitGrass(b.tile.coords, patch);
    }
    count = 0;
}

void DetailObjectSurface::ClearPatch(DOPatch& patch) {
    LOGD << "Clearing patch..." << std::endl;
    ClearGrassInstances(patch);
    patch.calculated = false;
    patch.keep = 0.0f;
}

void DetailObjectSurface::SetDensity(float _density) {
    density = _density;
}

void DetailObjectSurface::LoadWeightMap(const std::string& weight_path) {
    // weight_map = ImageSamplers::Instance()->ReturnRef(weight_path);
    weight_map = Engine::Instance()->GetAssetManager()->LoadSync<ImageSampler>(weight_path);
}

void DetailObjectSurface::SetMinEmbed(float _min_embed) {
    min_embed = _min_embed;
}

void DetailObjectSurface::SetMaxEmbed(float _max_embed) {
    max_embed = _max_embed;
}

void DetailObjectSurface::SetMinScale(float _min_scale) {
    min_scale = _min_scale;
}

void DetailObjectSurface::SetMaxScale(float _max_scale) {
    max_scale = _max_scale;
}

void DetailObjectSurface::SetViewDist(float _view_dist) {
    view_dist = _view_dist;
}

void DetailObjectSurface::SetCollisionType(CollisionType _collision) {
    collision_type = _collision;
}

void DetailObjectSurface::SetNormalConform(float _normal_conform) {
    normal_conform = _normal_conform;
}

void DetailObjectSurface::SetOverbright(float _overbright) {
    overbright = _overbright;
}

void DetailObjectSurface::SetJitterDegrees(float _jitter_degrees) {
    jitter_degrees = _jitter_degrees;
}

void DetailObjectSurface::SetColorTint(const vec3& tint) {
    batch.SetUniformVec3("color_tint", tint);
}

TriInt::TriInt(int a, int b, int c) {
    val[0] = a;
    val[1] = b;
    val[2] = c;
}

bool TriInt::operator<(const TriInt& other) const {
    return (val[0] < other.val[0] ||
            (val[0] == other.val[0] &&
             (val[1] < other.val[1] ||
              (val[1] == other.val[1] &&
               val[2] < other.val[2]))));
}

bool TriInt::operator==(const TriInt& other) const {
    return val[0] == other.val[0] &&
           val[1] == other.val[1] &&
           val[2] == other.val[2];
}

DOPatch::DOPatch() : calculated(false) {
}

// Overgrowth Online (user 12-19), for a patch of many blades (IsBladePatch). Characters parted it by its middle: nothing, or all of it at once. Where each blade
// of such a mesh stands, for envobject.vert to bend and widen it there; (0, 0), the mesh's own
// middle, for one plant as a mesh. A blade is what hangs together: its faces, and points that
// all but touch (its pieces aren't joined)
static void BladeRoots(const Model& model, std::vector<float>& roots) {
    const std::vector<GLfloat>& v = model.vertices;
    const size_t count = v.size() / 3;
    roots.assign(count * 2, 0.0f);
    if (count == 0) {
        return;
    }
    if (!IsBladePatch(model)) {
        return;
    }
    float low = v[1], high = v[1];
    for (size_t i = 0; i < count; ++i) {
        low = min(low, v[i * 3 + 1]);
        high = max(high, v[i * 3 + 1]);
    }
    const float height = high - low;
    std::vector<size_t> parent(count), order(count);
    for (size_t i = 0; i < count; ++i) {
        parent[i] = order[i] = i;
    }
    auto find = [&parent](size_t a) {
        while (parent[a] != a) {
            parent[a] = parent[parent[a]];
            a = parent[a];
        }
        return a;
    };
    for (size_t i = 0; i + 2 < model.faces.size(); i += 3) {
        parent[find(model.faces[i + 1])] = find(model.faces[i]);
        parent[find(model.faces[i + 2])] = find(model.faces[i]);
    }
    const float touch = height * 0.013f;
    std::sort(order.begin(), order.end(), [&v](size_t a, size_t b) { return v[a * 3] < v[b * 3]; });
    for (size_t i = 0; i < count; ++i) {
        const GLfloat* a = &v[order[i] * 3];
        for (size_t j = i + 1; j < count && v[order[j] * 3] - a[0] <= touch; ++j) {
            const GLfloat* b = &v[order[j] * 3];
            if (square(a[0] - b[0]) + square(a[1] - b[1]) + square(a[2] - b[2]) <= square(touch)) {
                parent[find(order[j])] = find(order[i]);
            }
        }
    }
    std::vector<vec3> sum(count, vec3(0.0f));  // (x, z, how many)
    for (size_t i = 0; i < count; ++i) {
        sum[find(i)] += vec3(v[i * 3], v[i * 3 + 2], 1.0f);
    }
    for (size_t i = 0; i < count; ++i) {
        const vec3& at = sum[find(i)];
        roots[i * 2] = at[0] / at[2];
        roots[i * 2 + 1] = at[1] / at[2];
    }
}

// Overgrowth Online: the same tuft for far off, as more indices into the same vertices. A card there is several strips bowed over its
// width, and all of it twice, for each side: what is left is its four corners. What isn't such a card keeps its own triangles
static void PlainCards(const Model& model, std::vector<GLuint>& plain) {
    const std::vector<GLfloat>&v = model.vertices, &n = model.normals, &uv = model.tex_coords;
    const size_t count = v.size() / 3;
    if (uv.size() < count * 2 || n.size() < count * 3) return;
    std::vector<GLuint> parent(count);
    std::map<std::array<int, 3>, GLuint> places;
    for (size_t i = 0; i < count; ++i) {
        const std::array<int, 3> at = {(int)lroundf(v[i * 3] * 5000.0f), (int)lroundf(v[i * 3 + 1] * 5000.0f), (int)lroundf(v[i * 3 + 2] * 5000.0f)};
        parent[i] = places.insert({at, (GLuint)i}).first->second;
    }
    auto find = [&parent](GLuint a) {
        while (parent[a] != a) a = parent[a] = parent[parent[a]];
        return a;
    };
    for (size_t i = 0; i + 2 < model.faces.size(); i += 3) {
        for (int k = 1; k < 3; ++k) parent[find(model.faces[i + k])] = find(model.faces[i]);
    }
    std::map<GLuint, std::pair<std::vector<GLuint>, std::vector<GLuint>>> cards;  // (its vertices, its indices)
    for (GLuint i = 0; i < count; ++i) cards[find(i)].first.push_back(i);
    for (size_t i = 0; i + 2 < model.faces.size(); i += 3) {
        auto& to = cards[find(model.faces[i])].second;
        to.insert(to.end(), model.faces.begin() + i, model.faces.begin() + i + 3);
    }
    for (auto& it : cards) {
        const auto& points = it.second.first;
        const auto& faces = it.second.second;
        if (faces.size() > 6 && faces.size() <= 72) {
            float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
            for (GLuint p : points) {
                for (int k = 0; k < 2; ++k) {
                    lo[k] = min(lo[k], uv[p * 2 + k]);
                    hi[k] = max(hi[k], uv[p * 2 + k]);
                }
            }
            GLuint corner[4];
            bool whole = hi[0] - lo[0] > 0.02f && hi[1] - lo[1] > 0.02f;
            for (int c = 0; c < 4 && whole; ++c) {
                const float u = c == 0 || c == 3 ? lo[0] : hi[0], w = c < 2 ? lo[1] : hi[1];
                float best = 1e9f;
                for (GLuint p : points) {
                    const float off = max(fabsf(uv[p * 2] - u) / (hi[0] - lo[0]), fabsf(uv[p * 2 + 1] - w) / (hi[1] - lo[1]));
                    // (of the two sides' the same: the one the first corner's normal is of)
                    const float turned = c ? 0.001f * (1.0f - (n[p * 3] * n[corner[0] * 3] + n[p * 3 + 1] * n[corner[0] * 3 + 1] + n[p * 3 + 2] * n[corner[0] * 3 + 2])) : 0.0f;
                    if (off < 0.06f && off + turned < best) {
                        best = off + turned;
                        corner[c] = p;
                    }
                }
                whole = best < 1e8f;
            }
            if (whole) {
                for (int c : {0, 1, 2, 0, 2, 3}) plain.push_back(corner[c]);
                continue;
            }
        }
        plain.insert(plain.end(), faces.begin(), faces.end());
    }
    if (plain.size() * 3 > model.faces.size() * 2) plain.clear();  // (not worth it)
}

void BatchModel::Create(const Model& detail_model, bool plant) {
    if (created) {
        return;
    }
    created = true;
    vec3 vec;
    int bvi = 0;  // Batch vertex index
    int bti = 0;  // Batch tex index
    int bfi = 0;  // Batch face index
    int start_faces;
    std::vector<GLuint> indices;
    std::vector<GLfloat> vertices;
    std::vector<GLfloat> normals;
    std::vector<GLuint> faces;
    std::vector<GLfloat> tangents;
    std::vector<GLfloat> bitangents;
    std::vector<GLfloat> tex_coords;
    unsigned num_vertices = 0;
    unsigned num_faces = 0;

    float vert_bounds[2];
    vert_bounds[0] = detail_model.vertices[1];
    vert_bounds[1] = detail_model.vertices[1];
    for (unsigned j = 3; j < detail_model.vertices.size(); j += 3) {
        vert_bounds[0] = min(vert_bounds[0], detail_model.vertices[j + 1]);
        vert_bounds[1] = max(vert_bounds[1], detail_model.vertices[j + 1]);
    }
    height = vert_bounds[1] - vert_bounds[0];
    floor = vert_bounds[0];

    for (unsigned i = 0; i < 1; ++i) {
        start_faces = num_vertices;
        num_faces += detail_model.faces.size() / 3;
        num_vertices += detail_model.vertices.size() / 3;
        vertices.resize(vertices.size() + detail_model.vertices.size());
        normals.resize(normals.size() + detail_model.normals.size());
        tangents.resize(tangents.size() + detail_model.tangents.size());
        bitangents.resize(bitangents.size() + detail_model.bitangents.size());
        tex_coords.resize(tex_coords.size() + detail_model.tex_coords.size());
        faces.resize(faces.size() + detail_model.faces.size());
        indices.resize(indices.size() + detail_model.vertices.size() / 3, i);
        for (unsigned j = 0; j < detail_model.vertices.size(); j += 3) {
            vertices[bvi + 0] = detail_model.vertices[j];
            vertices[bvi + 1] = detail_model.vertices[j + 1] - vert_bounds[0];
            vertices[bvi + 2] = detail_model.vertices[j + 2];
            normals[bvi + 0] = detail_model.normals[j];
            normals[bvi + 1] = detail_model.normals[j + 1];
            normals[bvi + 2] = detail_model.normals[j + 2];
            tangents[bvi + 0] = detail_model.tangents[j];
            tangents[bvi + 1] = detail_model.tangents[j + 1];
            tangents[bvi + 2] = detail_model.tangents[j + 2];
            bitangents[bvi + 0] = detail_model.bitangents[j];
            bitangents[bvi + 1] = detail_model.bitangents[j + 1];
            bitangents[bvi + 2] = detail_model.bitangents[j + 2];
            bvi += 3;
        }
        for (unsigned j = 0; j < detail_model.tex_coords.size(); j += 2) {
            tex_coords[bti + 0] = detail_model.tex_coords[j];
            tex_coords[bti + 1] = detail_model.tex_coords[j + 1];
            bti += 2;
        }
        for (unsigned j = 0; j < detail_model.faces.size(); j += 3) {
            faces[bfi + 0] = detail_model.faces[j] + start_faces;
            faces[bfi + 1] = detail_model.faces[j + 1] + start_faces;
            faces[bfi + 2] = detail_model.faces[j + 2] + start_faces;
            bfi += 3;
        }
    }

    std::vector<float> roots;
    BladeRoots(detail_model, roots);

    std::vector<BatchVertex> bvs(num_vertices);
    unsigned vert_index = 0;
    unsigned tex_index = 0;
    for (unsigned i = 0; i < num_vertices; ++i) {
        BatchVertex& bv = bvs[i];
        bv.px = vertices[vert_index + 0];
        bv.py = vertices[vert_index + 1];
        bv.pz = vertices[vert_index + 2];
        bv.nx = normals[vert_index + 0];
        bv.ny = normals[vert_index + 1];
        bv.nz = normals[vert_index + 2];
        bv.tx = tangents[vert_index + 0];
        bv.ty = tangents[vert_index + 1];
        bv.tz = tangents[vert_index + 2];
        bv.bx = bitangents[vert_index + 0];
        bv.by = bitangents[vert_index + 1];
        bv.bz = bitangents[vert_index + 2];
        bv.tu = tex_coords[tex_index + 0];
        bv.tv = tex_coords[tex_index + 1];
        bv.rx = roots[i * 2];
        bv.rz = roots[i * 2 + 1];
        vert_index += 3;
        tex_index += 2;
    }
    vboc.Fill(kVBOFloat | kVBOStatic, sizeof(BatchVertex) * num_vertices, &bvs[0]);
    std::vector<GLuint> plain;
    if (plant) PlainCards(detail_model, plain);
    plain_num_faces = (unsigned)plain.size();
    faces.insert(faces.end(), plain.begin(), plain.end());
    LOGD << "Detail object: " << num_faces << " triangles, far off " << plain.size() / 3 << std::endl;
    vboc_el.Fill(kVBOElement | kVBOStatic, sizeof(GLuint) * faces.size(), &faces[0]);
    instance_num_faces = detail_model.faces.size();
}

BatchModel::BatchModel() : created(false) {
}

bool CalculatedPatch::operator<(const CalculatedPatch& other) const {
    return coords < other.coords;
}

bool CalculatedPatch::operator==(const CalculatedPatch& other) const {
    return coords == other.coords;
}
