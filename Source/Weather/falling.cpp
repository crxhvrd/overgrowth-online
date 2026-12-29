// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
#include "falling.h"
#include "air.h"
#include "gusts.h"
#include "many.h"
#include "season.h"
#include "storm.h"

#include <Graphics/camera.h>
#include <Graphics/graphics.h>
#include <Graphics/model.h>
#include <Graphics/models.h>
#include <Graphics/raytrace.h>
#include <Graphics/shaders.h>
#include <Graphics/sky.h>
#include <Graphics/temporal.h>
#include <Graphics/textures.h>
#include <Graphics/vbocontainer.h>
#include <Graphics/vboringcontainer.h>
#include <Internal/config.h>
#include <Internal/profiler.h>
#include <Logging/logdata.h>
#include <Main/scenegraph.h>
#include <Math/vec2math.h>
#include <Math/vec3math.h>
#include <Objects/envobject.h>
#include <Objects/movementobject.h>
#include <Physics/bulletworld.h>
#include <Water/water.h>

#include <algorithm>
#include <cmath>

extern bool g_simple_shadows;
extern bool g_level_shadows;

extern Config config;

using Weather::DrawMany;
using Weather::Quad;

namespace {

const float kCell = 0.75f;          // metres; the grid: 48 across
const int kLooks = 160;             // places looked at a frame, at most
const int kDrops = 14000;
const float kNear = 8.0f, kFar = 21.0f;  // half of the drops within the first, all within the second
const float kUp = 11.0f, kDown = 7.0f;
const int kFlakes = 11000;
const float kFlakesNear = 6.0f, kFlakesFar = 19.0f;
const size_t kMostBits = 2200;
const float kSplash = 0.20f;        // seconds
const size_t kMostSplashes = 700, kMostLeaves = 3400;
const float kSheds = 38.0f;         // trees nearer than that lose leaves one sees
const float kLies = 14.0f;          // seconds a leaf stays where none lie (too far off)
const size_t kMostRest = 34;        // on the ground in one place of the grid; in autumn twice as many
const size_t kMostLitter = 18000;    // on the ground, seen
const size_t kMotes = 420, kMidges = 150, kButterflies = 16;
const float kLitter = 21.0f;        // of them in one place under a thick crown
const float kBlows = 0.24f;         // the push that begins to move them (weather_wind.glsl, WindPush)
const float kHangs = 0.72f;         // of them, those with more luck hang in the grass

float Smooth(float from, float to, float x) {
    const float t = std::max(0.0f, std::min(1.0f, (x - from) / (to - from)));
    return t * t * (3.0f - 2.0f * t);
}

GLState State(bool blend) {
    GLState s;
    s.blend = blend;
    s.cull_face = false;
    s.depth_test = true;
    s.depth_write = !blend;
    return s;
}



// The sun as the land has it (lighting150.glsl, GetDirectColor #NATURAL)
vec4 Sunlight(const SceneGraph* scenegraph) {
    const vec3 c = scenegraph->primary_light.color;
    const float luma = c[0] * 0.2126f + c[1] * 0.7152f + c[2] * 0.0722f;
    float day = std::max(0.0f, std::min(1.0f, (luma - 0.25f) / 0.65f));
    day = day * day * (3.0f - 2.0f * day);
    const float much = scenegraph->primary_light.intensity * (1.0f + 1.4f * day);
    return vec4((c + (vec3(luma) - c) * (0.35f * day)) * much, 1.0f);
}

void SetCommon(Shaders* shaders, SceneGraph* scenegraph, Camera* camera) {
    shaders->SetUniformMat4("view_proj", camera->GetProjMatrix() * camera->GetViewMatrix());
    shaders->SetUniformVec3("eye", camera->GetPos());
    shaders->SetUniformVec3("ws_light", scenegraph->primary_light.pos);
    shaders->SetUniformVec4("sunlight", Sunlight(scenegraph));
    shaders->SetUniformVec4("rough_at", scenegraph->sky->rough.Map());
    Textures::Instance()->bindTexture(scenegraph->sky->GetSpecularCubeMapTexture(), 2);
}

// The clouds' shadows, as the land has them; and without traced ones the shadow maps
void SetShadows(Shaders* shaders, SceneGraph* scenegraph, Camera* camera) {
    Graphics* graphics = Graphics::Instance();
    const LiveSky::Shade& clouds = LiveSky::Shadows();
    const TextureRef& map = scenegraph->sky->ShadeMap();
    const vec4 none(0.0f, 0.0f, 0.0f, 0.0f);
    shaders->SetUniformVec4("cloud_shade", map.valid() ? vec4(clouds.shade[0], clouds.shade[1], clouds.shade[2], clouds.shade[3]) : none);
    shaders->SetUniformVec4("cloud_shade_at", vec4(clouds.at[0], clouds.at[1], clouds.at[2], clouds.at[3]));
    shaders->SetUniformFloat("cloud_mean", clouds.mean);
    shaders->SetUniformVec4("weather_flash", Weather::Up().flash);
    if (map.valid()) {
        Textures::Instance()->bindTexture(map, TEX_CLOUD_SHADE);
    }
    if (!Raytrace::ShadowsTraced()) {  // (else the shadow maps, as the fog: fogbank.cpp)
        std::vector<mat4> maps(4);
        for (int i = 0; i < 4; ++i) {
            maps[i] = camera->biasMatrix * graphics->cascade_shadow_mat[i];
        }
        const bool any = graphics->cascade_shadow_depth_ref.valid();
        shaders->SetUniformMat4Array("shadow_matrix", maps);
        shaders->SetUniformInt("maps", !any ? 0 : g_simple_shadows || !g_level_shadows ? 1 : 4);
        if (any) {
            Textures::Instance()->bindTexture(graphics->cascade_shadow_depth_ref, 4);
        }
    }
}

// The grid's places, the nearest first (offsets from the middle, as x + z * across)
const std::vector<int>& Order(int across) {
    static std::vector<int> order;
    if (order.empty()) {
        for (int i = 0; i < across * across; ++i) {
            order.push_back(i);
        }
        auto far = [across](int i) {
            const int x = i % across - across / 2, z = i / across - across / 2;
            return x * x + z * z;
        };
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return far(a) < far(b); });
    }
    return order;
}

void AddRow(std::vector<float>& data, const vec3& at, float size, const quaternion& turn, const vec3& color, float sun, const vec3& was, float curl) {
    const float row[16] = {at[0], at[1], at[2], size, turn.entries[0], turn.entries[1], turn.entries[2], turn.entries[3],
                           color[0], color[1], color[2], sun, was[0], was[1], was[2], curl};
    data.insert(data.end(), row, row + 16);
}

// The air's eddies, large ones and small ones in them (sums of sines with no sources: what goes into a place comes out of it)
vec3 Eddies(const vec3& at, float time) {
    vec3 sum(0.0f);
    float size = 1.15f, much = 0.75f;
    for (int i = 0; i < 2; ++i) {
        const float x = at[0] * size + time * 0.7f + i * 2.1f, y = at[1] * size * 1.2f - time * 0.9f + i * 4.7f, z = at[2] * size + time * 0.5f + i * 1.3f;
        sum += vec3(std::sin(z) + 0.8f * std::cos(y), 0.7f * (0.9f * std::sin(x) + std::cos(z)), 0.8f * std::sin(y) + 0.9f * std::cos(x)) * much;
        size *= 2.7f;
        much *= 0.7f;
    }
    return sum;
}

// The ground's height as one sees it: sand's surface is some centimetres over what a ray meets there (SandGround::Sink)
float OnSand(const SceneGraph* scenegraph, const vec3& hit) {
    const float land = scenegraph->sky->snow.HasLand() ? scenegraph->sky->snow.Land(hit[0], hit[2]) : hit[1];
    return land > hit[1] && land < hit[1] + 0.2f ? land : hit[1];
}

float HowMany() {
    return config.HasKey("weather_leaves") ? std::max(0.0f, config["weather_leaves"].toNumber<float>()) : 1.0f;
}

}  // namespace

float Falling::Pick(float from, float to) {
    picks_ = picks_ * 1664525u + 1013904223u;
    return from + (to - from) * ((picks_ >> 8) & 0xFFFFFF) / 16777216.0f;
}

void Falling::Clear() {
    cells_.clear();
    crowns_.clear();
    near_.clear();
    drops_.clear();
    splashes_.clear();
    drips_.clear();
    spray_.clear();
    flakes_.clear();
    motes_.clear();
    butterflies_.clear();
    bits_.clear();
    leaves_.clear();
    afloat_.clear();
    runners_.clear();
    litter_.clear();
    stirred_ = true;
    crowns_of_ = 0;
    near_next_ = due_ = 0.0f;
    look_ = 0;
}

Falling::Cell& Falling::At(float x, float z) {
    const int a = (int)std::floor(x / kCell), b = (int)std::floor(z / kCell);
    return cells_[(b & (kAcross - 1)) * kAcross + (a & (kAcross - 1))];
}

// The trees' crowns (tree_baker.cpp: Data/Objects/Forest/<tree>_leaves.xml, the ones seen from near; about an arena _leaves_whole.xml, field_level.cpp)
void Falling::FindCrowns(SceneGraph* scenegraph) {
    const std::vector<EnvObject*>& all = scenegraph->visible_static_meshes_;
    if (crowns_of_ == all.size()) {
        return;
    }
    crowns_of_ = all.size();
    crowns_.clear();
    for (EnvObject* eo : all) {
        const std::string& file = eo->obj_file;
        if (file.find("Forest/") == std::string::npos || (file.find("_leaves.xml") == std::string::npos && file.find("_leaves_whole.xml") == std::string::npos)) {
            continue;
        }
        const Model& model = Models::Instance()->GetModel(eo->model_id_);
        const vec3 scale = eo->GetScale();
        vec3 half = (model.max_coords - model.min_coords) * 0.5f;
        for (int i = 0; i < 3; ++i) {
            half[i] *= std::fabs(scale[i]);
        }
        const float round = 0.5f * (half[0] + half[2]);
        if (round < 0.8f) {
            continue;
        }
        Crown c;
        c.middle = eo->GetTranslation();
        c.half = vec3(round, half[1], round);
        c.sheds = file.find("fir") == std::string::npos && file.find("pine") == std::string::npos;
        c.color = eo->GetColorTint();
        crowns_.push_back(c);
    }
    near_next_ = 0.0f;
    for (Cell& cell : cells_) {
        cell.x = 1 << 30;
    }
}

// A few places a frame, the nearest first: what is over them
void Falling::Look(SceneGraph* scenegraph, const vec3& eye) {
    if (cells_.empty()) {
        cells_.resize(kAcross * kAcross);
    }
    const std::vector<int>& order = Order(kAcross);
    BulletWorld* world = scenegraph->bullet_world_;
    const int mx = (int)std::floor(eye[0] / kCell), mz = (int)std::floor(eye[2] / kCell);
    int looks = 0;
    // (every frame the nearest quarter, and the next part of the rest)
    for (int k = 0; k < kAcross * kAcross / 2 && looks < kLooks; ++k) {
        const int n = kAcross * kAcross / 4, i = order[k < n ? k : n + (look_++ % (3 * n))];
        const int x = mx + i % kAcross - kAcross / 2, z = mz + i / kAcross - kAcross / 2;
        Cell& cell = cells_[(z & (kAcross - 1)) * kAcross + (x & (kAcross - 1))];
        if (cell.x == x && cell.z == z) {
            continue;
        }
        cell.x = x;
        cell.z = z;
        cell.afloat = false;
        ++looks;
        const vec3 at((x + 0.5f) * kCell, eye[1], (z + 0.5f) * kCell);
        vec3 hit;
        vec3 up(0.0f, 1.0f, 0.0f);
        cell.ground = world->CheckRayCollision(at + vec3(0.0f, 60.0f, 0.0f), at - vec3(0.0f, 40.0f, 0.0f), &hit, &up) != NULL ? hit[1] : -10000.0f;
        cell.up = up[1] < 0.0f ? up * -1.0f : up;
        cell.ground = OnSand(scenegraph, vec3(at[0], cell.ground, at[2]));
        const float top = Water::Top(at[0], at[2], cell.ground);
        cell.water = top > cell.ground;
        if (cell.water) {
            cell.ground = top;
            cell.up = vec3(0.0f, 1.0f, 0.0f);
        }
        cell.crown = -10000.0f;
        cell.keeps = 0.0f;
        for (int c : near_) {
            const Crown& t = crowns_[c];
            const float dx = (at[0] - t.middle[0]) / t.half[0], dz = (at[2] - t.middle[2]) / t.half[2], out = dx * dx + dz * dz;
            if (out < 0.85f) {
                cell.crown = std::max(cell.crown, t.middle[1] + t.half[1] * std::sqrt(1.0f - out));
                cell.keeps = std::max(cell.keeps, 0.82f - 0.35f * out);
            }
        }
        Litter(cell);
    }
}

bool Falling::Known(const Cell& cell, float x, float z) const {
    return cell.x == (int)std::floor(x / kCell) && cell.z == (int)std::floor(z / kCell) && cell.ground > -9999.0f;
}

float Falling::Ground(const Cell& cell, float x, float z) const {
    const float dx = x - (cell.x + 0.5f) * kCell, dz = z - (cell.z + 0.5f) * kCell;
    return cell.ground - (cell.up[0] * dx + cell.up[2] * dz) / std::max(0.35f, cell.up[1]);
}

// Lying on the ground, any way round
quaternion Falling::Flat(const vec3& up) {
    const vec3 n = normalize(up + vec3(Pick(-0.28f, 0.28f), 0.0f, Pick(-0.28f, 0.28f)));
    const quaternion round(vec4(0.0f, 1.0f, 0.0f, Pick(0.0f, 6.28f)));
    const vec3 axis(n[2], 0.0f, -n[0]);  // (up x n)
    const float across = length(axis);
    return across < 0.001f ? round : quaternion(vec4(axis / across, std::asin(std::min(1.0f, across)))) * round;
}

// Those that let go are mostly the old ones: green going yellow, then brown. In autumn they have the colour of their tree
vec3 Falling::Paint(const vec3& tree, float x, float z) {
    const Weather::Season& year = Weather::Year();
    if (Pick(0.0f, 1.0f) < 0.85f * year.turned * (1.0f - year.fresh)) {
        const vec3 brown(0.21f, 0.105f, 0.035f);
        return (Weather::Autumn(x, z) * 0.26f + (brown - Weather::Autumn(x, z) * 0.26f) * (Pick(0.0f, 1.0f) < 0.3f ? 0.85f : Pick(0.0f, 0.35f))) * Pick(0.75f, 1.25f);
    }
    const float old = Pick(0.0f, 1.0f);
    vec3 paint = old < 0.25f ? vec3(0.13f, 0.16f, 0.040f) : old < 0.60f ? vec3(0.32f, 0.23f, 0.045f) : vec3(0.22f, 0.10f, 0.030f);
    paint *= Pick(0.75f, 1.2f);
    const float luma = std::max(0.05f, tree[0] * 0.3f + tree[1] * 0.6f + tree[2] * 0.1f);
    for (int i = 0; i < 3; ++i) {
        paint[i] *= 0.6f + 0.4f * std::min(2.0f, tree[i] / luma);
    }
    return paint;
}

// The leaves that lie in one place: under the trees that shed them and a little around, more in some patches
void Falling::Litter(Cell& cell) {
    cell.rest.clear();
    cell.fallen = Weather::Year().fallen;
    stirred_ = true;
    if (cell.ground < -9999.0f || cell.up[1] < 0.72f || cell.afloat) {
        return;
    }
    const float x = (cell.x + 0.5f) * kCell, z = (cell.z + 0.5f) * kCell;
    Water::Spot spot;
    if (cell.water && !Water::At(x, z, &spot)) {
        return;
    }
    const float stays = cell.water && (spot.brook || length(spot.flow) > 0.12f) ? 0.30f : 1.0f;  // (a stream takes them along)
    float bare = 1.0f;
    vec3 tree(0.0f);
    float trees = 0.0f;
    for (int i : near_) {
        const Crown& c = crowns_[i];
        if (!c.sheds || cell.ground > c.middle[1] - 0.6f * c.half[1]) {
            continue;
        }
        const float dx = (x - c.middle[0]) / c.half[0], dz = (z - c.middle[2]) / c.half[2];
        const float under = std::min(1.0f, 1.35f + 0.35f * std::max(0.0f, Weather::Year().fallen - 1.0f) - std::sqrt(dx * dx + dz * dz) * 0.72f);  // (in autumn they lie farther out)
        if (under > 0.0f) {
            bare *= 1.0f - 0.9f * under;
            tree += c.color * under;
            trees += under;
        }
    }
    if (trees <= 0.0f) {
        return;
    }
    // (the same place has the same ones for everyone)
    const unsigned kept = picks_;
    picks_ = (unsigned)cell.x * 73856093u ^ (unsigned)cell.z * 19349663u;
    Pick(0.0f, 1.0f);
    const float patch = 0.5f + 0.5f * std::sin(x * 0.9f + 2.0f * std::sin(z * 0.55f)) * std::sin(z * 0.8f + 1.7f * std::sin(x * 0.47f));
    const float fallen = Weather::Year().fallen;
    const int many = (int)std::min(kMostRest * std::max(1.0f, fallen), HowMany() * kLitter * stays * fallen * (1.0f - bare) * (0.25f + 1.4f * patch * patch) + Pick(0.0f, 1.0f));
    for (int i = 0; i < many; ++i) {
        Rest r;
        r.at = vec3((cell.x + Pick(0.0f, 1.0f)) * kCell, 0.0f, (cell.z + Pick(0.0f, 1.0f)) * kCell);
        r.at[1] = Ground(cell, r.at[0], r.at[2]) + Pick(0.010f, 0.030f);
        r.turn = Flat(cell.up);
        r.color = Paint(tree / trees, r.at[0], r.at[2]) * 0.85f;
        r.size = Pick(0.032f, 0.062f);
        r.curl = Pick(0.4f, 1.6f);
        r.luck = Pick(0.0f, 1.0f);
        cell.rest.push_back(r);
    }
    picks_ = kept;
}

// Who moves through them
void Falling::FindRunners(SceneGraph* scenegraph, const vec3& eye) {
    runners_.clear();
    for (Object* o : scenegraph->movement_objects_) {
        const MovementObject* mo = (const MovementObject*)o;
        if (distance_squared(mo->position, eye) > 24.0f * 24.0f) {
            continue;
        }
        const Cell& cell = At(mo->position[0], mo->position[2]);
        if (!Known(cell, mo->position[0], mo->position[2])) {
            continue;
        }
        const float ground = Ground(cell, mo->position[0], mo->position[2]), high = mo->position[1] - ground;
        if (high > 1.6f || high < -0.6f) {
            continue;
        }
        Runner r;
        r.foot = vec3(mo->position[0], ground, mo->position[2]);
        r.way = vec3(mo->velocity[0], 0.0f, mo->velocity[2]);
        r.speed = length(r.way);
        if (r.speed > 14.0f) {
            r.way *= 14.0f / r.speed;
            r.speed = 14.0f;
        }
        r.fell = mo->velocity[1] < -3.0f ? std::min(12.0f, -mo->velocity[1]) : 0.0f;
        if (r.speed > 0.7f || r.fell > 0.0f) {
            runners_.push_back(r);
        }
    }
}

// One of them is off the ground
void Falling::Lift(Cell& cell, size_t which, const vec3& way) {
    const Rest r = cell.rest[which];
    cell.rest[which] = cell.rest.back();
    cell.rest.pop_back();
    stirred_ = true;
    Leaf l;
    l.at = l.was = r.at + vec3(0.0f, 0.03f, 0.0f);
    l.way = way;
    l.color = r.color;
    l.turn = r.turn;
    l.axis = normalize(vec3(Pick(-1.0f, 1.0f), Pick(-0.3f, 0.3f), Pick(-1.0f, 1.0f)) + vec3(0.001f));
    l.spin = Pick(3.0f, 9.0f) * (Pick(0.0f, 1.0f) < 0.5f ? -1.0f : 1.0f);
    l.phase = Pick(0.0f, 6.28f);
    l.size = r.size;
    l.curl = r.curl;
    l.ground = r.at[1] - 0.02f;
    l.sun = l.sun_to = cell.sun;
    l.look_next = 0.0f;
    l.age = 0.5f;  // (as large as it is, at once)
    l.lies = false;
    leaves_.push_back(l);
}

void Falling::Stir(float seconds) {
    const Weather::Air& air = Weather::Now();
    if (air.deep > 0.3f) {
        return;  // (they lie under the snow)
    }
    const float light = 1.0f - 0.7f * std::min(1.0f, air.wet);  // (wet ones stick)
    for (const Runner& r : runners_) {
        const float reach = 0.42f + 0.045f * r.speed + 0.05f * r.fell;
        const int x0 = (int)std::floor((r.foot[0] - reach) / kCell), x1 = (int)std::floor((r.foot[0] + reach) / kCell);
        const int z0 = (int)std::floor((r.foot[2] - reach) / kCell), z1 = (int)std::floor((r.foot[2] + reach) / kCell);
        for (int z = z0; z <= z1; ++z) {
            for (int x = x0; x <= x1; ++x) {
                Cell& cell = At((x + 0.5f) * kCell, (z + 0.5f) * kCell);
                if (cell.x != x || cell.z != z) {
                    continue;
                }
                for (size_t i = 0; i < cell.rest.size();) {
                    const vec3 off = cell.rest[i].at - r.foot;
                    const float away = std::sqrt(off[0] * off[0] + off[2] * off[2]), near = 1.0f - away / reach;
                    const float often = (1.7f * r.speed + 6.0f * r.fell) * light * near;
                    if (near <= 0.0f || std::fabs(off[1]) > 0.6f || leaves_.size() >= kMostLeaves || Pick(0.0f, 1.0f) > 1.0f - std::exp(-often * seconds)) {
                        ++i;
                        continue;
                    }
                    const vec3 side = vec3(off[0], 0.0f, off[2]) / std::max(0.05f, away);
                    const vec3 way = r.way * Pick(0.20f, 0.65f) + side * (r.speed * Pick(0.05f, 0.32f) + r.fell * Pick(0.2f, 0.6f)) +
                                     vec3(0.0f, Pick(0.25f, 1.0f) * (0.45f + 0.50f * r.speed + 0.40f * r.fell), 0.0f);
                    Lift(cell, i, way * (0.45f + 0.55f * light));
                }
            }
        }
    }
}

// The wind has them: each gust that runs over the ground takes some along, in patches, most of them only hopping over the ground and some
// high up; a whirl draws them in and up. Those that hang in the grass stay (`luck`)
void Falling::Blow(const vec3& eye, float seconds) {
    const Weather::Air& air = Weather::Now();
    const float dry = (1.0f - Smooth(0.10f, 0.45f, air.wet)) * (1.0f - Smooth(0.05f, 0.30f, air.deep));
    Weather::MoveWhirls(seconds, [this](float x, float z, float was) {
        const Cell& cell = At(x, z);
        return Known(cell, x, z) ? Ground(cell, x, z) : was;
    });
    if (config.HasKey("weather_count")) {  // (diagnostics)
        static float next = 0.0f;
        next -= seconds;
        if (next <= 0.0f) {
            next = 0.5f;
            size_t lie = 0, down = 0, close = 0;
            for (const Leaf& l : leaves_) {
                down += l.lies ? 1 : 0;
                close += !l.lies && distance_squared(l.at, eye) < 144.0f && l.at[1] < l.ground + 3.0f ? 1 : 0;
            }
            for (const Cell& cell : cells_) {
                lie += cell.rest.size();
            }
            const float gust = Weather::Gust(eye[0], eye[2]);
            LOGI << "Leaves: " << leaves_.size() - down << " fly, " << close << " of them close by, " << down << " just down, " << lie << " lie; wind " << length(air.wind) * 10.0f << " m/s of " << length(air.steady) * 10.0f << ", gust "
                 << gust << ", push " << Weather::Push(gust) << ", " << Weather::Whirls().size() << " whirls, "
                 << (Weather::Whirls().empty() ? 0.0f : distance(Weather::Whirls()[0].at, eye)) << " m away" << std::endl;
        }
    }
    if (dry <= 0.0f) {
        return;
    }
    // (an eighth of the grid a frame)
    const int parts = 8, many = kAcross * kAcross / parts;
    const size_t most = kMostLeaves * 4 / 5;
    const vec2 blows = air.wind * 10.0f;
    for (int k = 0; k < many; ++k) {
        Cell& cell = cells_[blown_++ & (kAcross * kAcross - 1)];
        if (cell.rest.empty() || leaves_.size() >= most) {
            continue;
        }
        const float x = (cell.x + 0.5f) * kCell, z = (cell.z + 0.5f) * kCell;
        const float gust = Weather::Gust(x, z), push = Weather::Push(gust);
        if (push <= kBlows) {
            continue;
        }
        const vec2 gone = air.gone * 1.4f;
        const float patch = Smooth(0.42f, 0.80f, Weather::Noise((x - gone[0]) / 2.3f, (z - gone[1]) / 2.3f));
        const float over = std::min(1.3f, push - kBlows), often = dry * (0.05f + 0.95f * patch) * 0.42f * over * over;
        const float dx = x - eye[0], dz = z - eye[2];
        float due = often * (1.0f - 0.85f * Smooth(7.0f, 17.0f, std::sqrt(dx * dx + dz * dz))) * cell.rest.size() * seconds * parts;
        for (; due > 0.0f && !cell.rest.empty() && leaves_.size() < most; due -= 1.0f) {
            if (due < 1.0f && Pick(0.0f, 1.0f) > due) {
                break;
            }
            const size_t which = (size_t)Pick(0.0f, cell.rest.size() - 0.01f);
            if (cell.rest[which].luck > kHangs) {
                continue;
            }
            const bool high = Pick(0.0f, 1.0f) < 0.30f + 0.25f * over;
            const float along = 0.35f + 0.55f * gust;
            Lift(cell, which, vec3(blows[0] * along, high ? Pick(1.0f, 2.2f) + 1.3f * over : Pick(0.35f, 0.9f), blows[1] * along));
        }
    }
    // A whirl begins where many lie, in a fresh wind, some way from the eye
    whirl_next_ -= seconds;
    const float fresh = length(air.wind);
    if (whirl_next_ <= 0.0f) {
        whirl_next_ = 0.5f;
        for (int k = 0; k < 24 && fresh > 0.15f && fresh < 0.9f && Weather::Whirls().size() < 2; ++k) {
            const float round = Pick(0.0f, 6.28f), far = Pick(5.0f, 15.0f), x = eye[0] + std::cos(round) * far, z = eye[2] + std::sin(round) * far;
            const Cell& cell = At(x, z);
            if (Known(cell, x, z) && cell.rest.size() >= 5 && cell.up[1] > 0.93f && std::fabs(cell.ground - eye[1]) < 6.0f) {
                Weather::BeginWhirl(vec3(x, Ground(cell, x, z), z), Pick(0.7f, 1.5f), Pick(2.8f, 4.4f), Pick(6.0f, 12.0f), Pick(0.0f, 1.0f));
                whirl_next_ = Pick(12.0f, 35.0f);
                break;
            }
        }
    }
    for (const Weather::Whirl& w : Weather::Whirls()) {
        const float reach = 1.7f * w.round;
        for (int z = (int)std::floor((w.at[2] - reach) / kCell); z <= (int)std::floor((w.at[2] + reach) / kCell); ++z) {
            for (int x = (int)std::floor((w.at[0] - reach) / kCell); x <= (int)std::floor((w.at[0] + reach) / kCell); ++x) {
                Cell& cell = At((x + 0.5f) * kCell, (z + 0.5f) * kCell);
                if (cell.x != x || cell.z != z) {
                    continue;
                }
                for (size_t i = 0; i < cell.rest.size();) {
                    float hold = 0.0f;
                    if (leaves_.size() < most && cell.rest[i].luck <= kHangs && Pick(0.0f, 1.0f) < 2.2f * dry * seconds) {
                        const vec3 way = Weather::InWhirls(cell.rest[i].at + vec3(0.0f, 0.1f, 0.0f), &hold);
                        if (hold > 0.15f) {
                            Lift(cell, i, way * 0.7f + vec3(0.0f, Pick(0.5f, 1.4f), 0.0f));
                            continue;
                        }
                    }
                    ++i;
                }
            }
        }
    }
}

// Those on the ground as they are drawn, the nearest first
void Falling::Gather(const vec3& eye) {
    const float deep = Weather::Now().deep;
    if (!stirred_ && distance_squared(eye, litter_eye_) < 0.25f && std::fabs(deep - buried_) < 0.01f) {
        return;
    }
    buried_ = deep;
    stirred_ = false;
    litter_eye_ = eye;
    litter_.clear();
    const std::vector<int>& order = Order(kAcross);
    const int mx = (int)std::floor(eye[0] / kCell), mz = (int)std::floor(eye[2] / kCell);
    for (int i : order) {
        const int x = mx + i % kAcross - kAcross / 2, z = mz + i / kAcross - kAcross / 2;
        const Cell& cell = cells_[(z & (kAcross - 1)) * kAcross + (x & (kAcross - 1))];
        if (cell.x != x || cell.z != z) {
            continue;
        }
        for (const Rest& r : cell.rest) {
            // (farther off fewer and fewer of them, each growing in)
            float seen = std::min(1.0f, (23.0f - 9.0f * r.luck - distance(r.at, eye)) / 2.5f);
            seen *= std::max(0.0f, std::min(1.0f, (0.10f + 0.30f * r.luck - deep) * 10.0f + (deep <= 0.0f ? 1.0f : 0.0f)));  // (the snow covers them, one after the other)
            if (seen > 0.02f) {
                AddRow(litter_, r.at, r.size * seen, r.turn, r.color, std::min(1.0f, cell.sun * (0.35f + 1.3f * r.luck)), r.at, r.curl);
            }
        }
        if (litter_.size() > kMostLitter * 16) {
            break;
        }
    }
}

void Falling::Float(const vec3& eye, float seconds) {
    const float kTakes = 24.0f, kLeaves = 27.0f;  // metres
    const size_t most = 1500;
    if (Water::Any()) {
        for (Cell& cell : cells_) {
            if (!cell.water || cell.rest.empty() || cell.x == 1 << 30 || afloat_.size() + cell.rest.size() > most) {
                continue;
            }
            const vec3 middle((cell.x + 0.5f) * kCell, cell.ground, (cell.z + 0.5f) * kCell);
            if (distance_squared(middle, eye) > kTakes * kTakes || Water::IceTop(middle[0], middle[2]) > cell.ground - 1.0f) {
                continue;  // (on ice they lie)
            }
            for (const Rest& r : cell.rest) {
                Afloat a;
                a.leaf = r;
                a.was = r.at;
                a.level = cell.ground;
                a.spin = Pick(-0.25f, 0.25f);
                a.sun = std::min(1.0f, cell.sun * (0.35f + 1.3f * r.luck));
                afloat_.push_back(a);
            }
            cell.rest.clear();
            cell.afloat = stirred_ = true;
        }
    }
    const vec2 blows = Weather::Now().wind * 10.0f;
    const float eases = std::min(1.0f, seconds * 2.2f);
    for (size_t i = 0; i < afloat_.size();) {
        Afloat& a = afloat_[i];
        Rest& r = a.leaf;
        a.was = r.at;
        const float away = distance_squared(r.at, eye);
        a.look_next -= seconds;
        bool gone = away > kLeaves * kLeaves, frozen = false;
        if (!gone && a.look_next <= 0.0f) {
            a.look_next = Pick(0.15f, 0.35f);
            Water::Spot spot;
            if (Water::At(r.at[0], r.at[2], &spot)) {
                a.level = spot.level;
                a.flow = spot.flow;
                a.aground = false;
                frozen = Water::IceTop(r.at[0], r.at[2]) > spot.level - 1.0f;
            } else {
                a.aground = true;
            }
            const Cell& cell = At(r.at[0], r.at[2]);
            if (Known(cell, r.at[0], r.at[2])) {
                a.sun += 0.4f * (std::min(1.0f, cell.sun * (0.35f + 1.3f * r.luck)) - a.sun);
            }
        }
        if (gone || frozen) {
            // (it stays where it has come to; what a stream has is gone)
            Cell& cell = At(r.at[0], r.at[2]);
            if (Known(cell, r.at[0], r.at[2]) && cell.water && length(a.flow) < 0.12f && cell.rest.size() < kMostRest) {
                r.at[1] = a.level + Pick(0.010f, 0.030f);
                cell.rest.push_back(r);
                stirred_ = true;
            }
            a = afloat_.back();
            afloat_.pop_back();
            continue;
        }
        // What the water does there: the wind's waves, those that come in, what somebody has stirred up
        const auto high = [&](float x, float z, vec3* stirs) {
            *stirs = vec3(0.0f, 0.0f, 0.0f);
            Water::Stirred(x, z, stirs);
            return Water::Wave(x, z) + Water::Comes(x, z) + (*stirs)[0];
        };
        vec3 stirs, other;
        const float e = 0.12f, h = high(r.at[0], r.at[2], &stirs);
        float leans_x = 0.0f, leans_z = 0.0f;
        if (away < 16.0f * 16.0f) {
            leans_x = std::max(-1.2f, std::min(1.2f, (high(r.at[0] + e, r.at[2], &other) - h) / e));
            leans_z = std::max(-1.2f, std::min(1.2f, (high(r.at[0], r.at[2] + e, &other) - h) / e));
        }
        if (!a.aground) {
            vec3 to = vec3(a.flow[0] + blows[0] * 0.022f, 0.0f, a.flow[1] + blows[1] * 0.022f);
            float grips = eases;
            for (const Runner& run : runners_) {  // (pushed before him, drawn along behind)
                const float dx = r.at[0] - run.foot[0], dz = r.at[2] - run.foot[2], off = std::sqrt(dx * dx + dz * dz);
                if (off < 0.75f) {
                    const float near = 1.0f - off / 0.75f;
                    to += (run.way * 0.55f + vec3(dx, 0.0f, dz) * (0.9f * run.speed / std::max(0.1f, off))) * near;
                    grips = std::min(1.0f, seconds * (2.2f + 9.0f * near));
                }
            }
            a.way += (to - a.way) * grips;
            a.way += vec3(-leans_x, 0.0f, -leans_z) * (3.2f * seconds);
            const vec3 step = (a.way + vec3(stirs[1], 0.0f, stirs[2]) * 0.8f) * seconds;
            vec3 there;
            if (Water::Stirred(r.at[0], r.at[2], &there) && !Water::Stirred(r.at[0] + step[0], r.at[2] + step[2], &there)) {
                a.way *= -0.2f;  // (a stone or the bank)
            } else {
                r.at += step;
            }
            a.spin += (a.flow[0] * 0.3f + stirs[1] * 2.0f - stirs[2] * 2.0f - 0.6f * a.spin) * seconds;
            r.turn = quaternion(vec4(0.0f, 1.0f, 0.0f, std::max(-4.0f, std::min(4.0f, a.spin)) * seconds)) * r.turn;
        }
        r.at[1] = a.level + h + 0.014f;
        a.out = normalize(vec3(-leans_x, 1.0f, -leans_z));
        ++i;
    }
}

void Falling::Rain(const vec3& eye, float seconds) {
    const Weather::Air& air = Weather::Now();
    const size_t want = (size_t)(kDrops * std::min(1.0f, air.rain * (air.storm ? 1.0f : 0.8f)));
    while (drops_.size() < want) {
        Drop d;
        const float wide = drops_.size() & 1 ? kNear : kFar;
        d.at = eye + vec3(Pick(-wide, wide), Pick(-kDown, kUp), Pick(-wide, wide));
        d.speed = Pick(6.5f, 9.5f);
        d.luck = Pick(0.0f, 1.0f);
        drops_.push_back(d);
    }
    if (drops_.size() > want) {
        drops_.resize(want);
    }
    const vec2 blows = air.wind * 10.0f;
    for (size_t i = 0; i < drops_.size(); ++i) {
        Drop& d = drops_[i];
        const float wide = i & 1 ? kNear : kFar;
        const float was = d.at[1];
        d.at += vec3(blows[0], -d.speed, blows[1]) * seconds;
        // (it leaves on one side of the box about the eye and comes in on the other)
        for (int k = 0; k < 3; k += 2) {
            const float off = d.at[k] - eye[k];
            if (off > wide || off < -wide) {
                d.at[k] -= 2.0f * wide * std::floor((off + wide) / (2.0f * wide));
            }
        }
        const Cell& cell = At(d.at[0], d.at[2]);
        const bool lands = d.at[1] <= cell.ground;
        if (lands && was > cell.ground && splashes_.size() < kMostSplashes && !(cell.crown > cell.ground && d.luck < cell.keeps) &&
            distance_squared(d.at, eye) < 13.0f * 13.0f) {
            Splash s;
            s.at = vec3(d.at[0], cell.ground + 0.01f, d.at[2]);
            s.age = 0.0f;
            s.size = Pick(0.025f, 0.055f);
            splashes_.push_back(s);
        }
        if (lands || d.at[1] < eye[1] - kDown || d.at[1] > eye[1] + kUp + 1.0f) {
            d.at[1] = eye[1] + kUp - Pick(0.0f, 1.0f);
            d.luck = Pick(0.0f, 1.0f);
            if (std::fabs(was - eye[1]) > 3.0f * kUp) {  // (the eye jumped)
                d.at[1] = eye[1] + Pick(-kDown, kUp);
            }
        }
    }
    for (size_t i = 0; i < drips_.size();) {
        Falls& d = drips_[i];
        d.speed += 9.8f * seconds;
        d.at[1] -= d.speed * seconds;
        if (d.at[1] <= d.ground) {
            if (Weather::Now().deep < 0.1f) {
                Burst(vec3(d.at[0], d.ground + 0.01f, d.at[2]), 0.015f);
            }
            d = drips_.back();
            drips_.pop_back();
        } else {
            ++i;
        }
    }
    for (size_t i = 0; i < spray_.size();) {
        Flies& d = spray_[i];
        d.way = d.way * (1.0f - 0.7f * seconds) - vec3(0.0f, 9.8f * seconds, 0.0f);
        d.at += d.way * seconds;
        if (d.at[1] <= d.level && d.way[1] < 0.0f) {
            if (d.size > 0.8f) {
                Burst(vec3(d.at[0], d.level + 0.01f, d.at[2]), 0.022f);
            }
            d = spray_.back();
            spray_.pop_back();
        } else {
            ++i;
        }
    }
    for (size_t i = 0; i < splashes_.size();) {
        splashes_[i].age += seconds;
        if (splashes_[i].age >= kSplash) {
            splashes_[i] = splashes_.back();
            splashes_.pop_back();
        } else {
            ++i;
        }
    }
}

float Falling::CellSize() { return kCell; }

void Falling::Burst(const vec3& at, float size) {
    if (splashes_.size() < kMostSplashes) {
        splashes_.push_back({at, 0.0f, size});
    }
}

void Falling::Drip(const vec3& at, float least) {
    if (drips_.size() < 400) {
        const Cell& cell = At(at[0], at[2]);
        const float ground = Known(cell, at[0], at[2]) ? Ground(cell, at[0], at[2]) : least;
        drips_.push_back({at, 0.0f, ground < at[1] ? std::max(least, ground) : least});
    }
}

void Falling::Spray(const vec3& at, const vec3& way, float level) {
    if (spray_.size() < 900) {
        spray_.push_back({at, way, level, Pick(0.5f, 1.0f)});
    }
}

bool Falling::Over(int x, int z, float* solid, float* keeps) const {
    if (cells_.empty()) {
        return false;
    }
    const Cell& cell = cells_[(z & (kAcross - 1)) * kAcross + (x & (kAcross - 1))];
    if (cell.x != x || cell.z != z || cell.ground < -9999.0f) {
        return false;
    }
    *solid = cell.ground;
    *keeps = cell.crown > cell.ground ? cell.keeps : 0.0f;
    return true;
}

// Flakes: slow, and carried by the wind and its eddies (those the shader's); as the drops, they go with the eye
void Falling::Snow(const vec3& eye, float seconds) {
    const Weather::Air& air = Weather::Now();
    const size_t want = (size_t)(kFlakes * std::min(1.0f, 0.25f + air.snow * 0.5f) * (air.snow > 0.0f ? std::min(1.0f, air.snow * 5.0f) : 0.0f));
    while (flakes_.size() < want) {
        Drop d;
        const float wide = flakes_.size() & 1 ? kFlakesNear : kFlakesFar;
        d.at = eye + vec3(Pick(-wide, wide), Pick(-wide, wide) * 0.6f, Pick(-wide, wide));
        d.speed = Pick(0.7f, 1.5f);
        d.luck = Pick(0.0f, 1.0f);
        flakes_.push_back(d);
    }
    if (flakes_.size() > want) {
        flakes_.resize(want);
    }
    const vec2 blows = air.wind * 8.0f;
    for (size_t i = 0; i < flakes_.size(); ++i) {
        Drop& d = flakes_[i];
        const float wide = i & 1 ? kFlakesNear : kFlakesFar;
        const float gust = 0.6f + 0.8f * d.luck;
        d.at += vec3(blows[0] * gust, -d.speed, blows[1] * gust) * seconds;
        for (int k = 0; k < 3; ++k) {
            const float half = k == 1 ? wide * 0.6f : wide, off = d.at[k] - eye[k];
            if (off > half || off < -half) {
                d.at[k] -= 2.0f * half * std::floor((off + half) / (2.0f * half));
            }
        }
    }
    for (size_t i = 0; i < bits_.size();) {
        Bit& b = bits_[i];
        b.age += seconds;
        if (b.age >= b.stays || (!b.dust && b.at[1] < b.ground && b.way[1] < 0.0f)) {
            b = bits_.back();
            bits_.pop_back();
            continue;
        }
        // (clumps fall, dust hangs and goes with the wind)
        const float slows = b.dust ? 3.5f : 0.9f;
        b.way += (vec3(blows[0], 0.0f, blows[1]) * (b.dust ? 0.6f : 0.15f) - b.way) * std::min(1.0f, slows * seconds);
        b.way[1] -= (b.dust ? 0.8f : 9.0f) * seconds;
        b.at += b.way * seconds;
        if (b.dust) {
            b.at[1] = std::max(b.at[1], b.ground + 0.03f);
        }
        ++i;
    }
}

void Falling::Throw(const std::vector<SnowGround::Puff>& puffs, Stuff stuff) {
    // (colours as the ground has them: weather_snow.glsl, weather_body.glsl)
    const vec3 usual[3] = {vec3(0.32f, 0.345f, 0.38f), vec3(0.30f, 0.24f, 0.16f), vec3(0.078f, 0.053f, 0.032f)};
    const float many[3] = {22.0f, 46.0f, 15.0f}, smokes[3] = {6.0f, 4.0f, 0.0f};
    for (const SnowGround::Puff& p : puffs) {
        const int clumps = (int)(p.much * many[stuff] + Pick(0.0f, 1.0f)), dust = smokes[stuff] > 0.0f ? (int)(p.much * smokes[stuff] + Pick(0.0f, 1.0f)) : 0;
        const vec3 color = p.color[0] > 0.0f ? p.color : usual[stuff];
        const float sun = Shade(p.at + vec3(0.0f, 0.2f, 0.0f), sun_way_);
        for (int i = 0; i < clumps + dust && bits_.size() < kMostBits; ++i) {
            Bit b;
            b.dust = i >= clumps;
            b.grain = stuff != kSnow;
            b.color = color * Pick(0.85f, 1.1f);
            b.sun = sun;
            b.at = p.at + vec3(Pick(-0.09f, 0.09f), Pick(-0.02f, 0.05f), Pick(-0.09f, 0.09f));
            b.way = p.way * Pick(0.15f, b.dust ? 0.4f : 0.6f) + vec3(Pick(-0.8f, 0.8f), Pick(0.3f, 1.9f) * (b.dust ? 0.5f : 1.0f) * (0.5f + 0.12f * length(p.way)), Pick(-0.8f, 0.8f));
            b.size = b.dust ? Pick(0.08f, 0.17f) : Pick(0.004f, 0.016f) * Pick(0.6f, 1.2f);
            b.age = 0.0f;
            if (stuff == kSand && !b.dust) {
                b.size = Pick(0.0015f, 0.005f);
            } else if (stuff == kMud) {
                b.size = Pick(0.002f, 0.008f) * Pick(0.6f, 1.2f);
            }
            b.stays = b.dust ? Pick(0.5f, 1.1f) : 1.6f;
            b.ground = p.at[1] - 0.06f;
            bits_.push_back(b);
        }
    }
}

// A leaf comes off
void Falling::Shed(SceneGraph* scenegraph, const Crown& c) {
    Leaf l;
    vec3 in;
    do {
        in = vec3(Pick(-1.0f, 1.0f), Pick(-1.0f, 0.7f), Pick(-1.0f, 1.0f));
    } while (dot(in, in) > 1.0f || dot(in, in) < 0.2f);
    l.at = c.middle + vec3(in[0] * c.half[0], in[1] * c.half[1], in[2] * c.half[2]) * 0.92f;
    l.was = l.at;
    vec3 hit;
    l.ground = scenegraph->bullet_world_->CheckRayCollision(l.at, l.at - vec3(0.0f, 60.0f, 0.0f), &hit) != NULL ? hit[1] : l.at[1] - 60.0f;
    l.ground = OnSand(scenegraph, vec3(l.at[0], l.ground, l.at[2]));
    l.way = vec3(0.0f);
    l.turn = quaternion(vec4(normalize(vec3(Pick(-1.0f, 1.0f), Pick(-1.0f, 1.0f), Pick(-1.0f, 1.0f)) + vec3(0.001f)), Pick(0.0f, 6.28f)));
    l.axis = normalize(vec3(Pick(-1.0f, 1.0f), Pick(-0.3f, 0.3f), Pick(-1.0f, 1.0f)) + vec3(0.001f));
    l.spin = Pick(2.0f, 6.5f) * (Pick(0.0f, 1.0f) < 0.5f ? -1.0f : 1.0f);
    l.phase = Pick(0.0f, 6.28f);
    l.size = Pick(0.034f, 0.066f);
    l.curl = Pick(0.4f, 1.5f);
    l.color = Paint(c.color, c.middle[0], c.middle[2]);
    l.sun = l.sun_to = 0.3f;
    l.look_next = l.age = 0.0f;
    l.lies = false;
    leaves_.push_back(l);
}

// How much of the sun gets through the crowns
float Falling::Shade(const vec3& at, const vec3& sun) const {
    float left = 1.0f;
    for (int k : near_) {
        const Crown& c = crowns_[k];
        vec3 from = at - c.middle, way = sun;
        for (int j = 0; j < 3; ++j) {
            from[j] /= c.half[j];
            way[j] /= c.half[j];
        }
        const float a = dot(way, way), b = dot(from, way), off = dot(from, from) - b * b / a;
        if (b < 0.0f && off < 1.0f) {
            left *= 0.05f + 0.95f * off * off;  // (a crown in leaf lets a twentieth through its middle)
        } else if (b >= 0.0f && dot(from, from) < 1.0f) {
            left *= 0.35f;  // (on its way out of it)
        }
    }
    return left;
}

void Falling::Leaves(SceneGraph* scenegraph, const vec3& eye, float seconds) {
    const Weather::Air& air = Weather::Now();
    const Weather::Season& year = Weather::Year();
    const vec3 sun = normalize(scenegraph->primary_light.pos);
    const float many = HowMany();
    for (int i : near_) {
        const Crown& c = crowns_[i];
        if (!c.sheds || many <= 0.0f || leaves_.size() >= kMostLeaves * 2 / 5) {  // (the rest is for those on the ground)
            continue;
        }
        const float push = std::min(1.3f, Weather::Push(Weather::Gust(c.middle[0], c.middle[2])));
        const float size = std::min(2.0f, c.half[0] * c.half[1] / 16.0f);
        // (none from new leaves; thick in autumn, from each tree in its time, until there are none left)
        const float goes = std::max(0.0f, std::min(1.0f, 1.5f * year.bare - 0.5f * Weather::Late(c.middle[0], c.middle[2])));
        const float sheds = year.fresh > 0.0f ? (1.0f - year.fresh) * (1.0f - year.bare) :
                                                goes > 0.97f ? 0.0f : 1.0f + 3.0f * year.turned + 11.0f * goes;
        const float rate = many * size * (0.40f + 9.0f * push * push) * (1.0f - 0.4f * std::min(1.0f, air.rain)) * sheds;
        if (Pick(0.0f, 1.0f) < rate * seconds) {
            Shed(scenegraph, c);
        }
    }
    const vec2 blows = air.wind * 10.0f;
    for (size_t i = 0; i < leaves_.size();) {
        Leaf& l = leaves_[i];
        l.was = l.at;
        l.age += seconds;
        if ((l.lies && l.age > kLies) || l.age > 60.0f || distance_squared(l.at, eye) > 60.0f * 60.0f) {
            l = leaves_.back();
            leaves_.pop_back();
            continue;
        }
        const float gust = Weather::Gust(l.at[0], l.at[2]), push = std::min(1.2f, Weather::Push(gust));
        if (l.lies) {
            // (a gust picks up those that have come down, not the wet ones)
            if (push > kBlows && air.wet < 0.4f && Pick(0.0f, 1.0f) < (push - kBlows) * 0.9f * seconds) {
                l.lies = false;
                l.age = 0.0f;
                l.way = vec3(blows[0] * 0.6f, Pick(0.9f, 2.2f), blows[1] * 0.6f);
                l.at[1] += 0.03f;
            }
        } else {
            // It drifts with the wind through its eddies, and sinks. Every now and then it tips over: then it sails off
            // another way, tumbles, or drops for a moment
            l.tips_next -= seconds;
            if (l.tips_next <= 0.0f) {
                l.tips_next = Pick(0.12f, 0.75f);
                const float how = Pick(0.0f, 1.0f), round = Pick(0.0f, 6.28f);
                const float far = how < 0.45f ? Pick(0.7f, 1.9f) : how < 0.8f ? Pick(0.1f, 0.6f) : 0.15f;
                l.glide = vec3(std::cos(round) * far, how < 0.45f ? Pick(0.0f, 0.9f) : how < 0.8f ? Pick(-0.4f, 0.3f) : Pick(-1.3f, -0.5f), std::sin(round) * far);
                l.spins = (how < 0.45f ? Pick(0.5f, 3.0f) : how < 0.8f ? Pick(6.0f, 17.0f) : Pick(2.0f, 6.0f)) * (Pick(0.0f, 1.0f) < 0.5f ? -1.0f : 1.0f);
                if (l.light == 1.0f) {
                    l.light = Pick(0.6f, 1.55f);
                }
            }
            const vec3 eddy = Eddies(l.at - vec3(blows[0], 0.0f, blows[1]) * (time_ * 0.6f), time_);
            const float rough = 0.55f + 2.6f * push * push;
            const float t = l.age * 2.3f + l.phase;
            vec3 to = vec3(blows[0], 0.0f, blows[1]) * (0.35f + 1.1f * gust * gust) + eddy * rough + l.glide * (0.8f + 0.8f * push) + vec3(0.0f, -1.3f / l.light + 0.35f * std::cos(t * 2.0f), 0.0f);
            for (const Runner& r : runners_) {  // (drawn along behind who runs past, round and round in the wake)
                const vec3 off = l.at - (r.foot + vec3(0.0f, 0.5f, 0.0f) - r.way * 0.08f);
                const float past = length(off);
                if (past < 1.7f) {
                    const float pull = 1.0f - past / 1.7f, side = off[0] * r.way[2] - off[2] * r.way[0] > 0.0f ? 1.0f : -1.0f;
                    to += (r.way * 0.7f + vec3(0.0f, 0.35f * r.speed, 0.0f)) * pull;
                    to += (vec3(off[2], 0.0f, -off[0]) * (side * 1.1f) + eddy * 0.55f) * (r.speed * pull);
                }
            }
            // (thrown up at the front of a gust, near the ground; round and round in a whirl)
            const float above = std::max(0.0f, l.at[1] - l.ground);
            if (above < 9.0f && push > 0.2f) {
                to[1] += std::min(3.2f, Weather::Rises(l.at[0], l.at[2], gust)) * std::exp(-above / 3.5f);
            }
            float hold = 0.0f;
            if (!Weather::Whirls().empty()) {
                const vec3 turns = Weather::InWhirls(l.at, &hold);
                to = to * (1.0f - hold) + turns + vec3(0.0f, -0.9f * hold, 0.0f) + eddy * (0.4f * hold);
            }
            l.way += (to - l.way) * std::min(1.0f, seconds * (3.0f + 5.0f * hold) * l.light);
            l.at += l.way * seconds;
            const float quick = std::min(3.0f, 0.6f + 0.35f * length(l.way - vec3(blows[0], 0.0f, blows[1]) * 0.5f) + push);
            l.spin += (l.spins - l.spin) * std::min(1.0f, seconds * 5.0f);
            l.axis = normalize(l.axis + vec3(eddy[2], eddy[0] * 0.5f, eddy[1]) * (1.8f * seconds) + vec3(0.0001f));
            l.turn = quaternion(vec4(l.axis, l.spin * quick * seconds)) * l.turn;
            Cell& cell = At(l.at[0], l.at[2]);
            const bool known = Known(cell, l.at[0], l.at[2]);
            const float ground = known ? Ground(cell, l.at[0], l.at[2]) : l.ground;
            if (known && ground < l.was[1] + 0.3f) {
                l.ground = ground;
            } else if (known && &cell != &At(l.was[0], l.was[2]) && ground < l.at[1] + 4.0f) {
                l.at = vec3(l.was[0], l.at[1], l.was[2]);  // (against a rock)
                l.way = vec3(l.way[0] * -0.25f, l.way[1], l.way[2] * -0.25f);
            }
            // (while it blows they don't lie down at once: they skip on over the ground)
            if (l.at[1] < l.ground + 0.02f && push > 0.8f * kBlows && air.wet < 0.4f && Pick(0.0f, 1.0f) < std::min(0.85f, 0.35f + 0.6f * push)) {
                l.at[1] = l.ground + 0.025f;
                l.way = vec3(l.way[0] * 0.75f, Pick(0.3f, 0.8f) + 0.9f * push * Pick(0.0f, 1.0f), l.way[2] * 0.75f);
                l.spins = Pick(6.0f, 15.0f) * (l.spins < 0.0f ? -1.0f : 1.0f);
            }
            if (l.at[1] < l.ground + 0.02f) {
                l.at[1] = l.ground + 0.02f;
                l.lies = true;
                l.age = known ? 0.0f : kLies - 1.5f;  // (too far off to be missed)
                l.turn = Flat(known ? cell.up : vec3(0.0f, 1.0f, 0.0f));
                if (known && l.ground == ground && l.size > 0.02f) {  // (it stays there; where they lie thick, instead of another)
                    Rest r;
                    r.at = l.at;
                    r.color = l.color;
                    r.turn = l.turn;
                    r.size = l.size;
                    r.curl = l.curl;
                    r.luck = Pick(0.0f, 0.9f);
                    if (cell.rest.size() < kMostRest * std::max(1.0f, year.fallen)) {
                        cell.rest.push_back(r);
                    } else {
                        cell.rest[(size_t)Pick(0.0f, cell.rest.size() - 0.01f)] = r;
                    }
                    stirred_ = true;
                    l = leaves_.back();
                    leaves_.pop_back();
                    continue;
                }
            }
        }
        // In the sun, or in a tree's shade?
        l.look_next -= seconds;
        if (l.look_next <= 0.0f) {
            l.look_next = Pick(0.15f, 0.35f);
            l.sun_to = Shade(l.at, sun);
        }
        l.sun += (l.sun_to - l.sun) * std::min(1.0f, seconds * 5.0f);
        ++i;
    }
}

void Falling::Update(SceneGraph* scenegraph, const vec3& eye, float seconds) {
    if (scenegraph->bullet_world_ == NULL) {
        return;
    }
    PROFILER_ZONE(g_profiler_ctx, "What falls");
    FindCrowns(scenegraph);
    near_next_ -= seconds;
    if (near_next_ <= 0.0f || distance_squared(eye, eye_) > 25.0f) {
        near_next_ = 0.5f;
        eye_ = eye;
        near_.clear();
        for (size_t i = 0; i < crowns_.size(); ++i) {
            const float dx = crowns_[i].middle[0] - eye[0], dz = crowns_[i].middle[2] - eye[2], far = kSheds + crowns_[i].half[0];
            if (dx * dx + dz * dz < far * far) {
                near_.push_back((int)i);
            }
        }
    }
    Look(scenegraph, eye);
    const vec3 sun = normalize(scenegraph->primary_light.pos);
    sun_way_ = sun;
    if (seconds > 0.0f) {
        time_ = time_ < 3600.0f ? time_ + seconds : 0.0f;
        Rain(eye, seconds);
        Snow(eye, seconds);
        FindRunners(scenegraph, eye);
        Stir(seconds);
        Blow(eye, seconds);
        Leaves(scenegraph, eye, seconds);
        Float(eye, seconds);
        Motes(scenegraph, eye, seconds);
        Butterflies(eye, sun, seconds);
    } else {
        for (Butterfly& b : butterflies_) {
            b.was = b.at;
        }
        for (Leaf& l : leaves_) {
            l.was = l.at;
        }
        for (Afloat& a : afloat_) {
            a.was = a.leaf.at;
        }
    }
    for (int k = 0; k < 48; ++k) {
        Cell& cell = cells_[shade_++ % (kAcross * kAcross)];
        if (cell.x != 1 << 30 && std::fabs(cell.fallen - Weather::Year().fallen) > 0.12f) {
            Litter(cell);
        }
        if (!cell.rest.empty()) {
            const float was = cell.sun;
            cell.sun = Shade(cell.rest[0].at, sun);
            stirred_ = stirred_ || std::fabs(cell.sun - was) > 0.03f;
        }
    }
    Gather(eye);
}

// Pollen and the seeds of grass and poplars on the warm air, in dry weather; the same places by night: fireflies
void Falling::Motes(const SceneGraph* scenegraph, const vec3& eye, float seconds) {
    const Weather::Air& air = Weather::Now();
    const vec3 c = scenegraph->primary_light.color;
    const bool dark = (c[0] * 0.3f + c[1] * 0.6f + c[2] * 0.1f) * scenegraph->primary_light.intensity < 0.12f;
    dark_ += ((dark ? 1.0f : 0.0f) - dark_) * (1.0f - std::exp(-seconds / 3.0f));
    const float dry = std::max(0.0f, 1.0f - 3.0f * std::max(air.rain, air.snow)), much = dark ? 0.24f * Weather::Year().fireflies : Weather::Year().pollen;
    const size_t flying = (size_t)(dark ? 0.0f : kMidges * dry * Weather::Year().insects);  // (the first ones: midges and bees)
    const size_t want = flying + (size_t)(kMotes * dry * much);
    const float wide = 10.0f, up = 4.5f, down = 2.5f;
    while (motes_.size() < want) {
        Drop d;
        d.at = eye + vec3(Pick(-wide, wide), Pick(-down, up), Pick(-wide, wide));
        d.luck = Pick(0.0f, 1.0f);
        d.speed = d.luck > 0.90f ? Pick(0.0040f, 0.0075f) : Pick(0.0011f, 0.0026f);
        motes_.push_back(d);
    }
    if (motes_.size() > want) {
        motes_.resize(want);
    }
    const float half[3] = {wide, 0.5f * (up + down), wide}, middle[3] = {eye[0], eye[1] + 0.5f * (up - down), eye[2]};
    for (size_t k = 0; k < motes_.size(); ++k) {
        Drop& d = motes_[k];
        if (k < flying) {  // (their own way, to and fro)
            const float t = time_ * (0.8f + 0.7f * d.luck) + d.luck * 700.0f;
            d.at += (Eddies(vec3(d.luck * 90.0f, 3.0f, d.luck * 50.0f), t * 2.3f) * 0.65f + Eddies(vec3(7.0f, d.luck * 130.0f, 1.0f), t * 7.0f) * 0.45f) * seconds;
        }
        const vec2 blows = air.wind * (dark ? 0.4f : 3.2f);
        d.at += (vec3(blows[0], d.luck > 0.90f ? -0.10f : 0.02f, blows[1]) + Eddies(d.at * 0.6f, time_ * 0.5f) * (0.10f + 0.5f * length(air.wind))) * seconds;
        for (int i = 0; i < 3; ++i) {  // (out on one side, in on the other)
            const float off = d.at[i] - middle[i];
            if (std::fabs(off) > half[i]) {
                d.at[i] -= 2.0f * half[i] * std::floor(off / (2.0f * half[i]) + 0.5f);
            }
        }
    }
}

// Over the meadow from one flower to the next, in dry weather and little wind. Each wing is two leaves (DrawLeaves)
void Falling::Butterflies(const vec3& eye, const vec3& sun, float seconds) {
    const Weather::Air& air = Weather::Now();
    const float likes = dark_ > 0.3f ? 0.0f : std::max(0.0f, 1.0f - 4.0f * std::max(air.rain, air.snow)) * std::max(0.0f, 1.0f - 0.8f * length(air.wind));
    const size_t want = (size_t)(kButterflies * likes * Weather::Year().insects + 0.5f);
    const float kReach = 15.0f;
    if (butterflies_.size() < want) {
        const float round = Pick(0.0f, 6.28f), far = Pick(5.0f, kReach);
        Butterfly b;
        b.at = eye + vec3(std::cos(round) * far, 0.0f, std::sin(round) * far);
        const Cell& cell = At(b.at[0], b.at[2]);
        if (Known(cell, b.at[0], b.at[2])) {
            b.at[1] = Ground(cell, b.at[0], b.at[2]) + Pick(0.4f, 1.4f);
            b.was = b.at;
            static const vec3 colors[4] = {vec3(2.9f, 2.9f, 2.5f), vec3(2.8f, 2.2f, 0.45f), vec3(2.6f, 1.15f, 0.30f), vec3(0.9f, 1.4f, 2.7f)};
            b.color = colors[std::min(3, (int)Pick(0.0f, 4.0f))] * Pick(0.85f, 1.1f);
            b.size = Pick(0.016f, 0.025f);
            b.phase = Pick(0.0f, 6.28f);
            butterflies_.push_back(b);
        }
    }
    const vec2 blows = air.wind * 2.0f;
    for (size_t i = 0; i < butterflies_.size();) {
        Butterfly& b = butterflies_[i];
        const float dx = b.at[0] - eye[0], dz = b.at[2] - eye[2];
        b.leaves += i >= want ? seconds : 0.0f;
        if (dx * dx + dz * dz > (kReach + 5.0f) * (kReach + 5.0f) || b.leaves > 8.0f || std::fabs(b.at[1] - eye[1]) > 14.0f) {
            b = butterflies_.back();
            butterflies_.pop_back();
            continue;
        }
        b.was = b.at;
        b.turn_next -= seconds;
        if (b.turn_next <= 0.0f) {
            b.turn_next = Pick(0.25f, 1.1f);
            const float round = b.heading + Pick(-1.5f, 1.5f);
            b.to = vec3(std::sin(round), 0.0f, std::cos(round)) * Pick(0.5f, 1.7f);
            const Cell& cell = At(b.at[0], b.at[2]);
            if (Known(cell, b.at[0], b.at[2])) {
                b.high = Ground(cell, b.at[0], b.at[2]) + (b.leaves > 0.0f ? 5.0f : Pick(0.35f, 1.5f));
            } else {
                b.high = b.at[1];
            }
            b.sun = Shade(b.at, sun);
        }
        b.to[1] = std::max(-1.0f, std::min(1.2f, (b.high - b.at[1]) * 1.6f));
        b.way += (b.to + vec3(blows[0], 0.0f, blows[1]) - b.way) * std::min(1.0f, seconds * 3.5f);
        const float beat = std::sin(b.phase);
        b.phase += seconds * (52.0f + 10.0f * b.to[1]);
        b.phase -= b.phase > 6.2831853f ? 6.2831853f : 0.0f;
        b.at += (b.way + vec3(0.0f, -0.45f * beat, 0.0f)) * seconds;  // (up with each beat of the wings)
        const float turn = std::remainder(std::atan2(b.way[0], b.way[2]) - b.heading, 6.2831853f);
        b.heading += turn * std::min(1.0f, seconds * 6.0f);
        ++i;
    }
}

void Falling::DrawLeaves(SceneGraph* scenegraph, Camera* camera) {
    if (leaves_.empty() && litter_.empty() && butterflies_.empty() && afloat_.empty()) {
        return;
    }
    PROFILER_GPU_ZONE(g_profiler_ctx, "Draw leaves");
    data_ = litter_;
    for (const Leaf& l : leaves_) {
        const float size = l.size * (l.lies ? std::min(1.0f, (kLies - l.age) / 1.5f) : std::min(1.0f, 0.2f + l.age * 2.0f));
        AddRow(data_, l.at, size, l.turn, l.color, l.sun, l.was, l.curl);
    }
    for (const Afloat& a : afloat_) {
        const Rest& r = a.leaf;
        const float seen = std::min(1.0f, (26.0f - 7.0f * r.luck - distance(r.at, eye_)) / 2.5f);
        if (seen > 0.02f) {
            const vec3 axis(a.out[2], 0.0f, -a.out[0]);
            const float across = length(axis);
            AddRow(data_, r.at, r.size * seen, across < 0.001f ? r.turn : quaternion(vec4(axis / across, std::asin(std::min(1.0f, across)))) * r.turn, r.color, a.sun, a.was, r.curl);
        }
    }
    for (const Butterfly& b : butterflies_) {
        const quaternion body = quaternion(vec4(0.0f, 1.0f, 0.0f, b.heading)) * quaternion(vec4(1.0f, 0.0f, 0.0f, -0.35f));
        const float beat = 0.45f + 0.95f * std::sin(b.phase);
        for (int k = 0; k < 4; ++k) {
            const float side = k & 1 ? 1.0f : -1.0f, back = k & 2 ? 1.0f : 0.0f, size = b.size * (1.0f - 0.22f * back);
            const quaternion turn = body * (quaternion(vec4(0.0f, 0.0f, 1.0f, side * beat)) * quaternion(vec4(0.0f, 1.0f, 0.0f, side * (1.05f + 1.0f * back))));
            const vec3 off = turn * vec3(0.0f, 0.0f, size * 0.9f);
            AddRow(data_, b.at + off, size, turn, b.color * (1.0f - 0.15f * back), b.sun, b.was + off, 0.0f);
        }
    }
    static VertexLayout layout;
    static Quad quad;
    quad.Make(3, 5);
    if (layout.Count() == 0) {
        layout.Add("corner", 0, 2);
        const char* names[4] = {"leaf_at", "leaf_turn", "leaf_color", "leaf_was"};
        for (int i = 0; i < 4; ++i) {
            layout.Add(names[i], 1, 4, GL_FLOAT, GL_FALSE, i * 4 * sizeof(GLfloat));
        }
        layout.SetDivisor(1, 1);
    }
    Graphics* graphics = Graphics::Instance();
    Shaders* shaders = Shaders::Instance();
    const bool motion = Temporal::InScene() && graphics->CurrentRenderTarget().num_color >= 3;
    if (motion) {
        graphics->SetDrawBuffers(3);
    }
    graphics->setGLState(State(false));
    // (with the sun's traced shadows: the ones on the ground have the ground's)
    const bool traced = Raytrace::ShadowsTraced();
    std::string name = motion ? "falling #LEAF #MOTION" : "falling #LEAF";
    if (traced) {
        name += Raytrace::GiReady() ? " #RT_LIGHTING #RT_GI" : " #RT_LIGHTING";
    }
    const int shader = shaders->returnProgram(name);
    shaders->setProgram(shader);
    shaders->SetUniformFloat("wet", std::min(1.0f, Weather::Now().wet));
    SetCommon(shaders, scenegraph, camera);
    SetShadows(shaders, scenegraph, camera);
    if (motion) {
        shaders->SetUniformMat4("taa_view_proj", Temporal::ViewProj());
        shaders->SetUniformMat4("taa_prev_view_proj", Temporal::PrevViewProj());
    }
    DrawMany(layout, quad, shader, data_, 16);
    if (motion) {
        graphics->SetDrawBuffers(1);
    }
}

void Falling::DrawRain(SceneGraph* scenegraph, Camera* camera) {
    if (drops_.empty() && splashes_.empty() && drips_.empty() && spray_.empty() && flakes_.empty() && bits_.empty() && motes_.empty()) {
        return;
    }
    PROFILER_GPU_ZONE(g_profiler_ctx, "Draw rain");
    Graphics* graphics = Graphics::Instance();
    Shaders* shaders = Shaders::Instance();
    static VertexLayout layout;
    static Quad quad;
    quad.Make(2, 2);
    if (layout.Count() == 0) {
        layout.Add("corner", 0, 2);
        layout.Add("drop_at", 1, 4);
        layout.Add("drop_way", 1, 4, GL_FLOAT, GL_FALSE, 4 * sizeof(GLfloat));
        layout.SetDivisor(1, 1);
    }
    const float pixel = 2.0f / (std::max(0.1f, camera->GetProjMatrix().entries[5]) * std::max(1, graphics->scene_dims[1]));
    graphics->setGLState(State(true));
    graphics->SetBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    const bool covers = graphics->multisample_framebuffer_exists && graphics->use_sample_alpha_to_coverage;
    if (covers) {  // (their alpha is how much one sees through them)
        graphics->setAlphaToCoverage(false);
    }
    const vec3 eye = camera->GetPos();
    data_.clear();
    const vec2 blows = Weather::Now().wind * 10.0f;
    for (const Drop& d : drops_) {
        const Cell& cell = At(d.at[0], d.at[2]);
        if (d.at[1] < cell.ground || (d.at[1] < cell.crown && d.luck < cell.keeps)) {
            continue;
        }
        const vec3 way(blows[0], -d.speed, blows[1]);
        const float speed = length(way), far = std::sqrt(distance_squared(d.at, eye)) / kFar;
        const float row[8] = {d.at[0], d.at[1], d.at[2], speed * 0.021f, way[0] / speed, way[1] / speed, way[2] / speed, 0.75f * std::max(0.0f, 1.0f - far * far * far)};
        data_.insert(data_.end(), row, row + 8);
    }
    for (const Falls& d : drips_) {
        const float row[8] = {d.at[0], d.at[1], d.at[2], 0.006f + 0.012f * d.speed, 0.0f, -1.0f, 0.0f, 0.9f};
        data_.insert(data_.end(), row, row + 8);
    }
    for (const Flies& d : spray_) {
        const float speed = std::max(0.05f, length(d.way));
        const float row[8] = {d.at[0], d.at[1], d.at[2], 0.007f + 0.012f * speed * d.size, d.way[0] / speed, d.way[1] / speed, d.way[2] / speed, 1.0f};
        data_.insert(data_.end(), row, row + 8);
    }
    if (!data_.empty()) {
        const int shader = shaders->returnProgram("falling #DROP");
        shaders->setProgram(shader);
        SetCommon(shaders, scenegraph, camera);
        shaders->SetUniformFloat("pixel", pixel);
        DrawMany(layout, quad, shader, data_, 8);
    }
    data_.clear();
    for (const Splash& s : splashes_) {
        const float row[8] = {s.at[0], s.at[1], s.at[2], s.size, 0.0f, 1.0f, 0.0f, s.age / kSplash};
        data_.insert(data_.end(), row, row + 8);
    }
    if (!data_.empty()) {
        const int shader = shaders->returnProgram("falling #SPLASH");
        shaders->setProgram(shader);
        SetCommon(shaders, scenegraph, camera);
        shaders->SetUniformFloat("pixel", pixel);
        DrawMany(layout, quad, shader, data_, 8);
    }
    DrawSnow(scenegraph, camera, pixel);
    if (covers) {
        graphics->setAlphaToCoverage(true);
    }
}

void Falling::DrawSnow(SceneGraph* scenegraph, Camera* camera, float pixel) {
    data_.clear();
    const vec3 eye = camera->GetPos();
    const vec2 blows = Weather::Now().wind * 8.0f;
    for (size_t i = 0; i < flakes_.size(); ++i) {
        const Drop& d = flakes_[i];
        const Cell& cell = At(d.at[0], d.at[2]);
        if (d.at[1] < cell.ground || (d.at[1] < cell.crown && d.luck < cell.keeps)) {
            continue;
        }
        const float wide = i & 1 ? kFlakesNear : kFlakesFar, far = std::sqrt(distance_squared(d.at, eye)) / wide;
        const float row[12] = {d.at[0], d.at[1], d.at[2], 0.0050f + 0.0070f * d.luck * d.luck, blows[0], -d.speed, blows[1], 0.95f * std::max(0.0f, std::min(1.0f, 2.2f * (1.0f - far))), 0.0f, 0.0f, 0.0f, -1.0f};
        data_.insert(data_.end(), row, row + 12);
    }
    for (const Drop& d : motes_) {
        const Cell& cell = At(d.at[0], d.at[2]);
        if (d.at[1] < cell.ground + 0.05f) {
            continue;
        }
        const float far = std::sqrt(distance_squared(d.at, eye)) / 10.0f, near = std::max(0.0f, 1.0f - far * far);
        // (each glows up for a moment, then is dark; 2 and more: its own light, falling.vert)
        const float beat = std::max(0.0f, std::sin(time_ * (1.1f + 0.7f * d.luck) + 60.0f * d.luck));
        const float row[12] = {d.at[0], d.at[1], d.at[2], dark_ > 0.5f ? 0.024f : d.speed, 0.0f, 0.0f, 0.0f,
                              dark_ > 0.5f ? 2.0f + near * beat * beat : near * (1.0f - 2.0f * dark_) * (d.luck > 0.90f ? 0.85f : 0.60f), 0.0f, 0.0f, 0.0f, -1.0f};
        data_.insert(data_.end(), row, row + 12);
    }
    for (const Bit& b : bits_) {
        const float t = b.age / b.stays;
        const float row[12] = {b.at[0], b.at[1], b.at[2], b.dust ? b.size * (1.0f + 1.6f * t) : b.size, b.way[0], b.way[1], b.way[2], b.grain ? (b.dust ? -1.0f - 0.16f * (1.0f - t) : 1.5f) : b.dust ? -0.22f * (1.0f - t) : 1.0f, b.color[0], b.color[1], b.color[2], b.sun};
        data_.insert(data_.end(), row, row + 12);
    }
    if (data_.empty()) {
        return;
    }
    static VertexLayout layout;
    static Quad quad;
    quad.Make(2, 2);
    if (layout.Count() == 0) {
        layout.Add("corner", 0, 2);
        layout.Add("drop_at", 1, 4);
        layout.Add("drop_way", 1, 4, GL_FLOAT, GL_FALSE, 4 * sizeof(GLfloat));
        layout.Add("drop_color", 1, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(GLfloat));
        layout.SetDivisor(1, 1);
    }
    Shaders* shaders = Shaders::Instance();
    std::string name = "falling #FLAKE";
    if (Raytrace::ShadowsTraced()) {
        name += Raytrace::GiReady() ? " #RT_LIGHTING #RT_GI" : " #RT_LIGHTING";
    }
    const int shader = shaders->returnProgram(name);
    shaders->setProgram(shader);
    SetCommon(shaders, scenegraph, camera);
    SetShadows(shaders, scenegraph, camera);
    shaders->SetUniformFloat("pixel", pixel);
    shaders->SetUniformFloat("time", time_);
    DrawMany(layout, quad, shader, data_, 12);
}
