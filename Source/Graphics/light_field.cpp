// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// See light_field.h
#include "light_field.h"

#include <Graphics/distance_shape.h>
#include <Graphics/models.h>
#include <Graphics/textures.h>
#include <Graphics/Vulkan/vk_field.h>
#include <Graphics/Vulkan/vk_gl.h>
#include <Internal/profiler.h>
#include <Logging/logdata.h>
#include <Main/scenegraph.h>
#include <Objects/envobject.h>
#include <Objects/terrainobject.h>
#include <Weather/winter.h>

#include <algorithm>
#include <atomic>
#include <cfloat>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#undef near
#undef far

namespace LightField {
namespace {

using VkField::kAcross;
using VkField::kBoxes;
using VkField::kBrick;
constexpr int kBricks[3] = {kAcross[0] / kBrick, kAcross[1] / kBrick, kAcross[2] / kBrick};
constexpr int kBrickCount = kBricks[0] * kBricks[1] * kBricks[2];
constexpr int kLater = 384;          // bricks put together anew in a frame because a thing changed, at most
constexpr float kLeastPoints = 0.75f;  // a thing whose radius is less than so many of a box' points isn't in it
constexpr uint32_t kNone = ~0u;

// ---- the models' distances, made on a thread

struct Order {
    int model;
    std::vector<float> vertices;
    std::vector<uint32_t> faces;
    bool flipped, leafy;
    float covered;
};
struct Made {
    int model;
    DistanceShape shape;
};

class Maker {
   public:
    ~Maker() {
        {
            std::lock_guard<std::mutex> hold(lock_);
            stop_ = true;
        }
        wake_.notify_all();
        if (thread_.joinable()) thread_.join();
    }
    void Give(std::unique_ptr<Order> order) {
        std::lock_guard<std::mutex> hold(lock_);
        orders_.push_back(std::move(order));
        if (!thread_.joinable()) thread_ = std::thread([this]() { Work(); });
        wake_.notify_one();
    }
    void Take(std::vector<Made>* out) {
        out->clear();
        std::lock_guard<std::mutex> hold(lock_);
        out->swap(made_);
    }

   private:
    void Work() {
        for (;;) {
            std::unique_ptr<Order> order;
            {
                std::unique_lock<std::mutex> hold(lock_);
                wake_.wait(hold, [this]() { return stop_ || !orders_.empty(); });
                if (stop_) return;
                order = std::move(orders_.front());
                orders_.pop_front();
            }
            Made made;
            made.model = order->model;
            MakeDistanceShape(order->vertices.data(), order->vertices.size() / 3, order->faces.data(), order->faces.size(), order->flipped, order->leafy, order->covered, &made.shape);
            std::lock_guard<std::mutex> hold(lock_);
            made_.push_back(std::move(made));
        }
    }
    std::mutex lock_;
    std::condition_variable wake_;
    std::deque<std::unique_ptr<Order>> orders_;
    std::vector<Made> made_;
    std::thread thread_;
    bool stop_ = false;
};
Maker g_maker;

// ----

struct Shape {
    enum { kWaits, kThere, kNothing } state = kWaits;
    VkField::Kind kind;
    vec3 low, high;               // what it reaches over, in the model's space
    std::vector<uint8_t> points;  // (until they are on the graphics card)
};

// What an object file says of how its things are here (string searches: once a file)
struct Look {
    std::string shader;
    bool left_out = false, leafy = false, plant = false, whole_tint = false;
};

struct Picture {
    uint32_t slot = kNone;
    vkgl::ImageInfo seen;  // (what it was when its average was taken: made anew when its file is there, or in winter)
};

struct Entry {
    EnvObject* obj;
    int model;
    bool leafy;
    vec3 low, high;  // in the world
    float radius;
    VkField::Thing thing;
    const ObjectFile* file;
};

struct Season {
    std::string picture;
    vec4 now;
};

struct State {
    bool on = false;
    SceneGraph* scene = nullptr;
    std::unordered_map<int, Shape> shapes;
    size_t shapes_end = 0;  // (bytes of them on the graphics card)
    std::unordered_map<const ObjectFile*, Look> looks;
    std::unordered_map<const ObjectFile*, Season> seasons;
    std::unordered_map<GLuint, Picture> pictures;
    std::vector<GLuint> picture_list;  // (by slot)
    size_t picture_next = 0;
    std::vector<Entry> entries;
    std::unordered_map<EnvObject*, uint32_t> where;  // (its entry)
    std::unordered_set<EnvObject*> changed, waiting;
    int ordered = 0;  // (models whose distances are being made)
    // The land
    const Terrain* land = nullptr;
    uint32_t land_mark = 0;
    std::vector<float> heights;
    bool heights_new = false;
    int land_across = 0;
    float land_wide = 1.0f;
    // The boxes
    float step = 0.0f;
    struct Box {
        bool there = false;
        int corner[3] = {0, 0, 0};             // the first brick, in the world
        std::vector<uint8_t> old;  // by a brick's place in the box: 1 must be put together anew
        int olds = 0;
    } boxes[kBoxes];
    std::string level;
    bool first = true, settled = false;  // (its first frame; once all of the level's things have been in)
    // This frame's
    VkField::Work work;
    std::vector<uint32_t> averages_done;
    std::vector<int> brick_of[kBoxes];
    std::vector<std::pair<uint32_t, uint32_t>> meets;
    std::unordered_map<int, uint32_t> kinds;  // (a model's place in work.kinds)
};
State s;

const Look& LookOf(const ObjectFile* file) {
    Look& look = s.looks[file];
    if (look.shader.empty() || look.shader != file->shader_name) {
        look = Look();
        look.shader = file->shader_name;
        const auto has = [&](const char* what) { return look.shader.find(what) != std::string::npos; };
        look.left_out = has("#INVISIBLE") || has("#WATER") || has("#SCROLL");
        look.plant = has("#PLANT");
        look.leafy = look.plant || has("#ALPHA");
        look.whole_tint = has("#METALNESS_PBR");
    }
    return look;
}

// A colour texture's slot; its average is taken this frame if it is new, or another picture by now
uint32_t PictureSlot(const std::vector<TextureAssetRef>& refs) {
    if (refs.empty() || !refs[0].valid()) {
        return kNone;
    }
    const GLuint texture = Textures::Instance()->returnTexture(refs[0]);
    if (texture == 0) {
        return kNone;
    }
    Picture& p = s.pictures[texture];
    if (p.slot == kNone && s.picture_list.size() < VkField::kPictures) {
        p.slot = (uint32_t)s.picture_list.size();
        s.picture_list.push_back(texture);
        vkgl::Image(texture, &p.seen);
        s.work.averages.push_back({texture, p.slot});
    }
    return p.slot;
}

void Spoil(const vec3& low, const vec3& high, float radius) {
    for (int b = 0; b < kBoxes; ++b) {
        State::Box& box = s.boxes[b];
        const float cell = s.step * 0.25f * std::pow(3.0f, (float)b), brick = cell * kBrick;
        if (!box.there || radius < kLeastPoints * cell) {
            continue;
        }
        int from[3], to[3];
        bool any = true;
        for (int k = 0; k < 3; ++k) {
            from[k] = std::max(0, (int)std::floor((low[k] - cell * VkField::kFar) / brick) - box.corner[k]);
            to[k] = std::min(kBricks[k] - 1, (int)std::floor((high[k] + cell * VkField::kFar) / brick) - box.corner[k]);
            any = any && from[k] <= to[k];
        }
        if (!any) {
            continue;
        }
        for (int z = from[2]; z <= to[2]; ++z) {
            for (int y = from[1]; y <= to[1]; ++y) {
                for (int x = from[0]; x <= to[0]; ++x) {
                    uint8_t& old = box.old[(z * kBricks[1] + y) * kBricks[0] + x];
                    box.olds += old ? 0 : 1;
                    old = 1;
                }
            }
        }
    }
}

void SpoilAll() {
    for (State::Box& box : s.boxes) {
        std::fill(box.old.begin(), box.old.end(), (uint8_t)1);
        box.olds = (int)box.old.size();
    }
}

void Drop(EnvObject* obj) {
    const auto it = s.where.find(obj);
    if (it == s.where.end()) {
        return;
    }
    const uint32_t at = it->second;
    Spoil(s.entries[at].low, s.entries[at].high, s.entries[at].radius);
    s.where.erase(it);
    if (at + 1 != s.entries.size()) {
        s.entries[at] = s.entries.back();
        s.where[s.entries[at].obj] = at;
    }
    s.entries.pop_back();
}

float LeavesLeft(const ObjectFile* file) {
    Season& season = s.seasons[file];
    if (season.picture.empty()) {
        season.picture = file->color_map;
        season.now = Weather::WinterLeaf(season.picture);
    }
    return 1.0f - 0.85f * std::max(0.0f, std::min(1.0f, season.now[0]));
}

vec3 Turned(const vec3& tint, const ObjectFile* file) {
    const float turned = std::max(0.0f, std::min(1.0f, s.seasons[file].now[1]));
    const vec3 brown(1.45f, 0.75f, 0.45f);
    return vec3(tint[0] * (1.0f + (brown[0] - 1.0f) * turned), tint[1] * (1.0f + (brown[1] - 1.0f) * turned), tint[2] * (1.0f + (brown[2] - 1.0f) * turned));
}

// False: its model's distances aren't there yet
bool Enter(EnvObject* obj) {
    if (!obj->enabled_ || obj->transparent || !obj->ofr.valid() || obj->attached_ != nullptr || obj->placeholder_ || obj->model_id_ < 0 || obj->ofr->draw_near > 0.0f ||
        obj->sphere_radius_ < kLeastPoints * 0.25f * s.step) {
        return true;
    }
    const ObjectFile* file = obj->ofr.operator->();
    const Look& look = LookOf(file);
    if (look.left_out) {
        return true;
    }
    // (a crown as its patches of leaf, made for rays: ObjectFile::gi_model)
    const bool patches = look.leafy && obj->gi_model_id_ >= 0;
    const int id = patches ? obj->gi_model_id_ : obj->model_id_;
    const auto found = s.shapes.find(id);
    if (found == s.shapes.end()) {
        const Model& model = Models::Instance()->GetModel(id);
        Shape& shape = s.shapes[id];
        if (model.vertices.empty() || model.faces.empty()) {
            shape.state = Shape::kNothing;
            return true;
        }
        std::unique_ptr<Order> order(new Order);
        order->model = id;
        order->vertices.assign(model.vertices.begin(), model.vertices.end());
        order->faces.assign(model.faces.begin(), model.faces.end());
        order->flipped = !patches && obj->winding_flip;
        order->leafy = look.leafy;
        order->covered = patches ? 1.0f : 0.4f;
        ++s.ordered;
        g_maker.Give(std::move(order));
        return false;
    }
    const Shape& shape = found->second;
    if (shape.state != Shape::kThere) {
        return shape.state == Shape::kNothing;
    }
    Entry e;
    e.obj = obj;
    e.model = id;
    e.file = file;
    e.leafy = look.leafy;
    mat4 t = obj->GetTransform();
    if (patches) {
        const vec3 at = file->gi_offset + Models::Instance()->GetModel(id).old_center - Models::Instance()->GetModel(obj->model_id_).old_center;
        for (int i = 0; i < 3; ++i) {
            t.entries[12 + i] += t.entries[i] * at[0] + t.entries[4 + i] * at[1] + t.entries[8 + i] * at[2];
        }
    }
    const vec3 middle = (shape.low + shape.high) * 0.5f, half = (shape.high - shape.low) * 0.5f;
    float across = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float c = t.entries[i] * middle[0] + t.entries[4 + i] * middle[1] + t.entries[8 + i] * middle[2] + t.entries[12 + i];
        const float r = std::fabs(t.entries[i]) * half[0] + std::fabs(t.entries[4 + i]) * half[1] + std::fabs(t.entries[8 + i]) * half[2];
        if (!std::isfinite(c) || !std::isfinite(r)) {
            return true;
        }
        e.low[i] = c - r;
        e.high[i] = c + r;
        across = std::max(across, r);
    }
    e.radius = across;
    const float flat = std::fabs(t.entries[0] * (t.entries[5] * t.entries[10] - t.entries[6] * t.entries[9]) - t.entries[4] * (t.entries[1] * t.entries[10] - t.entries[2] * t.entries[9]) +
                                 t.entries[8] * (t.entries[1] * t.entries[6] - t.entries[2] * t.entries[5]));
    if (flat < 1e-9f) {
        return true;
    }
    const mat4 inverse = invert(t);
    for (int row = 0; row < 3; ++row) {
        for (int c = 0; c < 4; ++c) {
            e.thing.to_model[row * 4 + c] = inverse.entries[c * 4 + row];
        }
    }
    e.thing.kind = 0;
    e.thing.picture = PictureSlot(obj->texture_ref_);
    // (its tint as its draw has it: rt_gi.comp's Albedo)
    vec3 tint = obj->RtDisplayTint();
    e.thing.mask = look.leafy || look.whole_tint ? kNone : PictureSlot(obj->normal_texture_ref_);
    float leaves = 1.0f;
    if (look.plant) {
        leaves = LeavesLeft(file);
        tint = Turned(tint, file);
    } else if (look.leafy) {
        tint = vec3(1.0f);
    }
    e.thing.tint = 0;
    for (int i = 0; i < 3; ++i) {
        e.thing.tint |= (uint32_t)(std::max(0.0f, std::min(1.0f, tint[i] * 0.5f)) * 255.0f + 0.5f) << (8 * i);
    }
    e.thing.tint |= (uint32_t)(leaves * 255.0f + 0.5f) << 24;
    s.where[obj] = (uint32_t)s.entries.size();
    s.entries.push_back(e);
    Spoil(e.low, e.high, e.radius);
    return true;
}

void Reset() {
    s.entries.clear();
    s.where.clear();
    s.changed.clear();
    s.waiting.clear();
    s.looks.clear();
    s.seasons.clear();
    s.pictures.clear();
    s.picture_list.clear();
    s.shapes.clear();  // (model ids come again for others in the next level)
    s.shapes_end = 0;
    s.land = nullptr;
    s.heights.clear();
    s.land_across = 0;
    s.settled = false;
    for (State::Box& box : s.boxes) {
        box.there = false;
    }
    s.work = VkField::Work();
}

// (what is being made for a level that is gone comes in too: waited for and thrown away)
int g_strays = 0;

void Land(SceneGraph* scenegraph) {
    const TerrainObject* to = scenegraph->terrain_object_;
    const Terrain* land = to != nullptr && to->enabled_ ? &to->terrain_ : nullptr;
    const uint32_t mark = land != nullptr ? land->HeightsMark() : 0;
    if (land == s.land && mark == s.land_mark) {
        return;
    }
    s.land = land;
    s.land_mark = mark;
    s.heights.clear();
    s.land_across = 0;
    if (land != nullptr) {
        land->ReadHeights(&s.heights, &s.land_across, &s.land_wide);
        s.heights_new = !s.heights.empty();
    }
    SpoilAll();
}

void TakeMade() {
    static std::vector<Made> made;
    g_maker.Take(&made);
    bool any = false;
    for (Made& m : made) {
        if (g_strays > 0) {
            --g_strays;
            continue;
        }
        --s.ordered;
        Shape& shape = s.shapes[m.model];
        const DistanceShape& d = m.shape;
        const size_t bytes = (d.points.size() + 3) & ~(size_t)3;
        if (d.points.empty() || s.shapes_end + bytes > VkField::ShapesRoom()) {
            shape.state = Shape::kNothing;
            continue;
        }
        VkField::Kind& k = shape.kind;
        k = VkField::Kind();
        for (int i = 0; i < 3; ++i) {
            k.low[i] = d.low[i];
            k.size[i] = d.size[i];
            shape.low[i] = d.low[i];
            shape.high[i] = d.low[i] + d.cell * (d.size[i] - 1);
        }
        k.cell = d.cell;
        k.depth = d.depth;
        k.leaves = d.leaves;
        k.start = (uint32_t)s.shapes_end;
        if (s.work.shapes.empty()) {
            s.work.shapes_at = s.shapes_end;
        }
        s.work.shapes.insert(s.work.shapes.end(), d.points.begin(), d.points.end());
        s.work.shapes.resize(s.work.shapes.size() + bytes - d.points.size(), 0);
        s.shapes_end += bytes;
        shape.state = Shape::kThere;
        any = true;
    }
    if (any) {
        std::vector<EnvObject*> again(s.waiting.begin(), s.waiting.end());
        s.waiting.clear();
        for (EnvObject* obj : again) {
            if (!Enter(obj)) s.waiting.insert(obj);
        }
    }
}

// A picture a frame: is it still the one whose average was taken? (Its file came in later; winter changed it)
void LookAgain() {
    if (s.picture_list.empty()) {
        return;
    }
    s.picture_next = (s.picture_next + 1) % s.picture_list.size();
    const GLuint texture = s.picture_list[s.picture_next];
    Picture& p = s.pictures[texture];
    vkgl::ImageInfo now;
    if (!vkgl::Image(texture, &now) || (now.image == p.seen.image && now.levels == p.seen.levels && now.width == p.seen.width)) {
        return;
    }
    p.seen = now;
    s.work.averages.push_back({texture, p.slot});
    for (const Entry& e : s.entries) {
        if (e.thing.picture == p.slot || e.thing.mask == p.slot) Spoil(e.low, e.high, e.radius);
    }
}

// The leaves' season, now and then
void Seasons() {
    static int wait = 0;
    if (++wait < 90) {
        return;
    }
    wait = 0;
    std::unordered_set<const ObjectFile*> other;
    for (auto& season : s.seasons) {
        const vec4 now = Weather::WinterLeaf(season.second.picture);
        if (std::fabs(now[0] - season.second.now[0]) > 0.12f || std::fabs(now[1] - season.second.now[1]) > 0.12f) {
            season.second.now = now;
            other.insert(season.first);
        }
    }
    if (other.empty()) {
        return;
    }
    for (const Entry& e : s.entries) {
        if (other.count(e.file)) s.changed.insert(e.obj);
    }
}

// The bricks of one box that must be put together, and what is in reach of each
void Gather(int b, const vec3& eye) {
    State::Box& box = s.boxes[b];
    const float cell = s.step * 0.25f * std::pow(3.0f, (float)b), brick = cell * kBrick;
    std::vector<uint8_t>& old = box.old;
    if ((int)old.size() != kBrickCount) {
        old.assign(kBrickCount, 1);
        box.there = false;
    }
    int corner[3];
    for (int k = 0; k < 3; ++k) {
        corner[k] = (int)std::floor(eye[k] / brick + 0.5f) - kBricks[k] / 2;
    }
    std::vector<int>& of = s.brick_of[b];
    of.assign(kBrickCount, -1);
    std::vector<VkField::Brick>& out = s.work.bricks[b];
    out.clear();
    const bool moved = !box.there || memcmp(corner, box.corner, sizeof(corner)) != 0;
    if (!moved && box.olds == 0) {
        s.work.cell[b] = cell;
        return;
    }
    const int gone[3] = {corner[0] - box.corner[0], corner[1] - box.corner[1], corner[2] - box.corner[2]};
    if (moved && box.there) {
        // (what the box had is where it was in the world: its marks go along)
        static std::vector<uint8_t> before;
        before = old;
        box.olds = 0;
        for (int z = 0; z < kBricks[2]; ++z) {
            for (int y = 0; y < kBricks[1]; ++y) {
                for (int x = 0; x < kBricks[0]; ++x) {
                    const int px = x + gone[0], py = y + gone[1], pz = z + gone[2];
                    const bool had = px >= 0 && py >= 0 && pz >= 0 && px < kBricks[0] && py < kBricks[1] && pz < kBricks[2];
                    uint8_t& mark = old[(z * kBricks[1] + y) * kBricks[0] + x];
                    mark = !had ? 2 : before[(pz * kBricks[1] + py) * kBricks[0] + px];  // (2: now, whatever else is to be done)
                    box.olds += mark ? 1 : 0;
                }
            }
        }
    }
    memcpy(box.corner, corner, sizeof(corner));
    const bool all = !box.there;
    int later = 0, low[3] = {kBricks[0], kBricks[1], kBricks[2]}, high[3] = {-1, -1, -1};
    for (int i = 0; i < kBrickCount; ++i) {
        if (!old[i] && !all) {
            continue;
        }
        if (!all && old[i] == 1 && ++later > kLater) {
            continue;
        }
        const int at[3] = {i % kBricks[0], i / kBricks[0] % kBricks[1], i / (kBricks[0] * kBricks[1])};
        VkField::Brick one = {};
        for (int k = 0; k < 3; ++k) {
            one.at[k] = corner[k] + at[k];
            low[k] = std::min(low[k], at[k]);
            high[k] = std::max(high[k], at[k]);
        }
        of[i] = (int)out.size();
        out.push_back(one);
    }
    s.work.cell[b] = cell;
    if (out.empty()) {
        return;
    }
    vec3 from, to;
    for (int k = 0; k < 3; ++k) {
        from[k] = (corner[k] + low[k]) * brick - cell * VkField::kFar;
        to[k] = (corner[k] + high[k] + 1) * brick + cell * VkField::kFar;
    }
    // Which of the things reach into which of them
    s.meets.clear();
    std::unordered_map<int, uint32_t>& kinds = s.kinds;
    static std::vector<uint32_t> counts;
    counts.assign(out.size() + 1, 0);
    for (const Entry& e : s.entries) {
        if (e.radius < kLeastPoints * cell || e.low[0] > to[0] || e.high[0] < from[0] || e.low[2] > to[2] || e.high[2] < from[2] || e.low[1] > to[1] || e.high[1] < from[1]) {
            continue;
        }
        int first[3], last[3];
        for (int k = 0; k < 3; ++k) {
            first[k] = std::max(low[k], (int)std::floor((e.low[k] - cell * VkField::kFar) / brick) - corner[k]);
            last[k] = std::min(high[k], (int)std::floor((e.high[k] + cell * VkField::kFar) / brick) - corner[k]);
        }
        uint32_t thing = kNone;
        for (int z = first[2]; z <= last[2]; ++z) {
            for (int y = first[1]; y <= last[1]; ++y) {
                for (int x = first[0]; x <= last[0]; ++x) {
                    const int at = of[(z * kBricks[1] + y) * kBricks[0] + x];
                    if (at < 0) {
                        continue;
                    }
                    if (thing == kNone) {
                        thing = (uint32_t)s.work.things.size();
                        s.work.things.push_back(e.thing);
                        const auto kind = kinds.emplace(e.model, (uint32_t)s.work.kinds.size());
                        if (kind.second) s.work.kinds.push_back(s.shapes[e.model].kind);
                        s.work.things.back().kind = kind.first->second;
                    }
                    s.meets.emplace_back((uint32_t)at, thing);
                    ++counts[at + 1];
                }
            }
        }
    }
    const uint32_t base = (uint32_t)s.work.list.size();
    s.work.list.resize(base + s.meets.size());
    for (size_t i = 0; i < out.size(); ++i) {
        out[i].count = counts[i + 1];
        counts[i + 1] += counts[i];
        out[i].first = base + counts[i];
    }
    for (const auto& m : s.meets) {
        s.work.list[base + counts[m.first]++] = m.second;
    }
}

}  // namespace

void Changed(EnvObject* obj) {
    if (s.on) s.changed.insert(obj);
}

void Removed(EnvObject* obj) {
    if (!s.on) {
        return;
    }
    s.changed.erase(obj);
    s.waiting.erase(obj);
    Drop(obj);
}

const VkField::Work* Update(SceneGraph* scenegraph, const vec3& eye, float step) {
    PROFILER_ZONE(g_profiler_ctx, "Light field: what is new");
    const std::string level = scenegraph->level_path_.GetFullPathStr();
    if (!s.on || s.scene != scenegraph || s.level != level) {
        Off();
        s.on = s.first = true;
        s.scene = scenegraph;
        s.level = level;
        for (EnvObject* obj : scenegraph->visible_static_meshes_) s.changed.insert(obj);
    }
    if (s.step != step) {
        s.step = step;
        for (State::Box& box : s.boxes) box.there = false;
        for (EnvObject* obj : scenegraph->visible_static_meshes_) s.changed.insert(obj);  // (which are too small: by the step)
    }
    Land(scenegraph);
    TakeMade();
    LookAgain();
    Seasons();
    if (!s.changed.empty()) {
        std::unordered_set<EnvObject*> changed;
        changed.swap(s.changed);
        for (EnvObject* obj : changed) {
            Drop(obj);
            s.waiting.erase(obj);
            if (!Enter(obj)) s.waiting.insert(obj);
        }
    }
    s.work.list.clear();
    s.work.things.clear();
    s.work.kinds.clear();
    s.kinds.clear();
    for (int b = 0; b < kBoxes; ++b) {
        Gather(b, eye);
        for (int k = 0; k < 3; ++k) {
            s.work.low[b][k] = s.boxes[b].corner[k] * (s.work.cell[b] * kBrick);
        }
    }
    s.work.land = s.land_across > 1;
    s.work.land_across = s.land_across;
    s.work.land_wide = s.land_wide;
    s.work.land_color = s.land != nullptr && s.land->color_texture_ref.valid() ? Textures::Instance()->returnTexture(s.land->color_texture_ref) : 0;
    s.work.heights = s.heights_new ? &s.heights : nullptr;
    // (at first, and once more when the level's things are all in: until then the light grew among half of them)
    int olds = 0;
    for (const State::Box& box : s.boxes) olds += box.there ? std::max(0, box.olds - kLater) : 0;
    s.work.start_over = s.first || (!s.settled && s.ordered == 0 && olds == 0);
    return &s.work;
}

void Done(bool done) {
    if (!done) {
        return;
    }
    bool olds = false;
    for (int b = 0; b < kBoxes; ++b) {
        State::Box& box = s.boxes[b];
        if (!box.there) {
            std::fill(box.old.begin(), box.old.end(), (uint8_t)0);
            box.olds = 0;
            box.there = true;
            continue;
        }
        for (int i = 0; i < (int)s.brick_of[b].size() && box.olds > 0; ++i) {
            if (s.brick_of[b][i] >= 0 && box.old[i]) {
                box.old[i] = 0;
                --box.olds;
            }
        }
        olds = olds || box.olds > 0;
    }
    s.first = false;
    if (s.work.start_over && !olds && s.ordered == 0 && !s.settled) {
        s.settled = true;
        LOGI << "Light field: " << s.entries.size() << " things of " << s.shapes.size() << " models, " << (s.shapes_end >> 10) << " KB of distances, land "
             << s.land_across << " heights a side" << std::endl;
    }
    s.heights_new = false;
    s.work.shapes.clear();
    s.work.averages.clear();
}

void Off() {
    if (!s.on) {
        return;
    }
    g_strays += s.ordered;
    s.ordered = 0;
    Reset();
    s.on = false;
    s.scene = nullptr;
}

}  // namespace LightField
