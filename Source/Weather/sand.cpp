// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
#include "sand.h"
#include "air.h"
#include "bodyparts.h"
#include "snow.h"

#include <Graphics/graphics.h>
#include <Graphics/shaders.h>
#include <Graphics/textures.h>
#include <Graphics/vbocontainer.h>
#include <Internal/profiler.h>
#include <Main/scenegraph.h>
#include <Math/vec3math.h>
#include <Objects/movementobject.h>
#include <Objects/terrainobject.h>
#include <Threading/job_system.h>
#include <Water/water.h>

#include <algorithm>
#include <cmath>

namespace {

const float kTracks = 14.0f;  // who treads is looked for this far off
const float kNoLand = -10000.0f;
const int kWorn = 24;         // tiles looked at a frame
const float kSinks = 0.105f;  // how much lower than its surface one stands on dry, deep sand
const float kFirm = 0.012f;   // ... on what the waves have wet
const float kDry = 0.70f, kDamp = 1.7f;  // how steep it stands (35 degrees; damp sand keeps the print's walls)

float Smooth(float from, float to, float x) {
    x = std::max(0.0f, std::min(1.0f, (x - from) / (to - from)));
    return x * x * (3.0f - 2.0f * x);
}

int Down(float x) { return (int)std::floor(x); }

uint64_t Key(int x, int z) { return (uint64_t)(uint32_t)x << 32 | (uint32_t)z; }

}  // namespace

void SandGround::Clear() {
    if (map_.valid()) {
        Textures::Instance()->PinUnit(TEX_SAND, false);
    }
    *this = SandGround();
}

void SandGround::Wipe(int x, int z) {
    Tile& tile = TileAt(x, z);
    for (int k = 0; k < kTile; ++k) {
        Place* row = &At(x * kTile, z * kTile + k);
        std::fill(row, row + kTile, Place());
    }
    tile.changed = tile.trodden;  // (else it is smooth there already)
    tile.trodden = tile.known = false;
    tile.slides = -1.0;
}

// Its places' land, and how steep the sand stands here
void SandGround::Know(const SnowGround& ground, int x, int z) {
    if (!Within(x, z)) {
        return;
    }
    Tile& tile = TileAt(x, z);
    if (tile.known) {
        return;
    }
    tile.known = tile.changed = true;
    static std::vector<float> land;
    land.resize((size_t)kTile * kTile);
    ground.LandOf(x * kTile, z * kTile, kTile, kPlace, land.data());
    for (int b = 0; b < kTile; ++b) {
        for (int a = 0; a < kTile; ++a) {
            At(x * kTile + a, z * kTile + b).land = land[(size_t)b * kTile + a];
        }
    }
    const float wide = kTile * kPlace, water = Water::Still((x + 0.5f) * wide, (z + 0.5f) * wide);
    const float damp = water > kNoLand ? Smooth(0.55f, 0.15f, land[(size_t)(kTile / 2) * kTile + kTile / 2] - water) : 0.0f;
    tile.stands = kDry + (kDamp - kDry) * std::max(damp, 0.8f * std::min(1.0f, Weather::Now().rain * 2.0f));
}

// Something is pressed in there: the mesh takes the land's place on that tile (its corners' heights are its neighbours' too)
void SandGround::Touch(const SnowGround& ground, int x, int z) {
    Tile& tile = TileAt(x, z);
    tile.changed = true;
    if (!tile.trodden) {
        tile.trodden = true;
        tile.seen = now_;
        for (int k = 0; k < 9; ++k) {
            Know(ground, x + k % 3 - 1, z + k / 3 - 1);
        }
    }
}

// Where it is steeper than sand stands it slides, from the higher place to the lower: all that leaves one comes to the other. (Only its own
// slope: a dune steeper than that stays as it is)
void SandGround::Slide(const SnowGround& ground, int x, int z) {
    const float least = TileAt(x, z).stands * kPlace;
    float most = 0.0f;
    int touched = 0;  // (of the tile to its right 1, below 2)
    for (int b = 0; b < kTile; ++b) {
        for (int a = 0; a < kTile; ++a) {
            Place& p = At(x * kTile + a, z * kTile + b);
            for (int k = 0; k < 2; ++k) {
                const bool out = k == 0 ? a == kTile - 1 : b == kTile - 1;
                if (out && (!Within(x + (k == 0), z + (k == 1)) || !TileAt(x + (k == 0), z + (k == 1)).known)) {
                    continue;
                }
                Place& q = At(x * kTile + a + (k == 0), z * kTile + b + (k == 1));
                if (p.deep == q.deep || p.land <= kNoLand || q.land <= kNoLand) {
                    continue;
                }
                const float lies = p.land - q.land, d = lies - p.deep + q.deep, over = std::fabs(d) - std::max(least, std::fabs(lies));
                if (over <= 0.0004f) {
                    continue;
                }
                const float move = (d > 0.0f ? 0.2f : -0.2f) * over;
                p.deep += move;
                q.deep -= move;
                most = std::max(most, std::fabs(move));
                touched |= out ? 1 << k : 0;
            }
        }
    }
    if (most <= 0.0f) {
        return;
    }
    Touch(ground, x, z);
    const double till = most > 0.0003f ? now_ + 0.25 : -1.0;
    TileAt(x, z).slides = std::max(TileAt(x, z).slides, till);
    for (int k = 0; k < 2; ++k) {
        if (touched >> k & 1) {
            Touch(ground, x + (k == 0), z + (k == 1));
            Tile& next = TileAt(x + (k == 0), z + (k == 1));
            next.slides = std::max(next.slides, till);
        }
    }
}

// What one stands on goes down under the sand, once where the water is is known: by the water it is firm. Only the ground of bodies; things
// that lie on it (weapons) lie on top
void SandGround::Sink(TerrainObject* land) {
    Terrain& terrain = land->terrain_;
    const Model& model = terrain.GetModel();
    std::vector<float> down(model.vertices.size() / 3, 0.0f);
    Jobs::ParallelFor((int)down.size(), 4096, [&](int begin, int end) {
        for (int i = begin; i < end; ++i) {
            const float u = model.tex_coords[i * 2], v = model.tex_coords[i * 2 + 1];
            const vec3 weights = Terrain::MapColor(terrain.weight_bitmap, u, v).xyz();
            const float much = Smooth(0.35f, 0.85f, 1.0f - weights[0] - weights[1] - weights[2]);
            if (much <= 0.0f) {
                continue;
            }
            const float pale = Smooth(0.16f, 0.26f, std::pow(Terrain::MapColor(terrain.color_bitmap, u, v)[0], 2.2f));
            const float* at = &model.vertices[i * 3];
            const float water = Water::Still(at[0], at[2]), over = water > kNoLand ? at[1] - water : 9.0f;
            down[i] = much * pale * (kFirm + (kSinks - kFirm) * Smooth(0.20f, 0.95f, over));
        }
    });
    land->SinkGround(down);
}

// A tile that leaves the map, and one that comes back to it
void SandGround::Keep(int x, int z) {
    const Tile& tile = TileAt(x, z);
    if (!tile.trodden) {
        return;
    }
    if (left_.size() >= kKept) {
        auto oldest = left_.begin();
        for (auto i = left_.begin(); i != left_.end(); ++i) {
            oldest = i->second.tile.seen < oldest->second.tile.seen ? i : oldest;
        }
        left_.erase(oldest);
    }
    Left& to = left_[Key(x, z)];
    to.tile = tile;
    to.places.resize((size_t)kTile * kTile);
    for (int k = 0; k < kTile; ++k) {
        const Place* row = &At(x * kTile, z * kTile + k);
        std::copy(row, row + kTile, &to.places[(size_t)k * kTile]);
    }
}

bool SandGround::Bring(int x, int z) {
    const auto found = left_.find(Key(x, z));
    if (found == left_.end()) {
        return false;
    }
    for (int k = 0; k < kTile; ++k) {
        const Place* row = &found->second.places[(size_t)k * kTile];
        std::copy(row, row + kTile, &At(x * kTile, z * kTile + k));
    }
    Tile& tile = TileAt(x, z);
    tile = found->second.tile;
    tile.changed = true;
    tile.slides = -1.0;
    left_.erase(found);
    return true;
}

// The map goes with the eye, tile by tile: what comes in at one side was never trodden, or is as it was left (and wears by the time since)
void SandGround::Follow(const SnowGround& ground, const vec3& eye) {
    const float tile = kTile * kPlace;
    const int x = Down(eye[0] / tile + 0.5f) - kTiles / 2, z = Down(eye[2] / tile + 0.5f) - kTiles / 2;
    if (x == x_ && z == z_) {
        return;
    }
    for (int b = z_; b < z_ + kTiles; ++b) {
        for (int a = x_; a < x_ + kTiles; ++a) {
            if (a < x || b < z || a >= x + kTiles || b >= z + kTiles) {
                Keep(a, b);
            }
        }
    }
    for (int b = z; b < z + kTiles; ++b) {
        for (int a = x; a < x + kTiles; ++a) {
            if (!Within(a, b)) {
                Wipe(a, b);
                Bring(a, b);
            }
        }
    }
    x_ = x;
    z_ = z;
    // (the mesh's corners at a tile's edge need the land of the one beside it)
    for (int k = 0; k < kTiles * kTiles; ++k) {
        const int a = x_ + k % kTiles, b = z_ + k / kTiles;
        if (TileAt(a, b).trodden) {
            for (int n = 0; n < 9; ++n) {
                Know(ground, a + n % 3 - 1, b + n / 3 - 1);
            }
        }
    }
}

// Something round from `a` to `b`, its underside at `low_a` and `low_b` there: the sand gives way under it, and what was there lies about
// it, most of all behind (pushed back by the foot)
void SandGround::Press(const SnowGround& ground, const vec3& a, const vec3& b, float round, float low_a, float low_b, const vec3& way, float soft) {
    const float edge = 0.022f, rim = 0.075f, reach = round + edge + rim;
    const int first_x = x_ * kTile, first_z = z_ * kTile;
    const int x0 = std::max(first_x, Down((std::min(a[0], b[0]) - reach) / kPlace)), x1 = std::min(first_x + kSide, Down((std::max(a[0], b[0]) + reach) / kPlace) + 1);
    const int z0 = std::max(first_z, Down((std::min(a[2], b[2]) - reach) / kPlace)), z1 = std::min(first_z + kSide, Down((std::max(a[2], b[2]) + reach) / kPlace) + 1);
    if (x0 >= x1 || z0 >= z1) {
        return;
    }
    for (int z = Down((float)z0 / kTile); z <= Down((float)(z1 - 1) / kTile); ++z) {
        for (int x = Down((float)x0 / kTile); x <= Down((float)(x1 - 1) / kTile); ++x) {
            Know(ground, x, z);
        }
    }
    const float ux = b[0] - a[0], uz = b[2] - a[2], len = ux * ux + uz * uz, speed = std::sqrt(way[0] * way[0] + way[2] * way[2]);
    // (what is firm gives way a little too: the harder, the deeper)
    const float least = 0.035f * soft * std::min(1.0f, 0.62f + 0.09f * length(way));
    float dug = 0.0f, room = 0.0f, hardest = 0.0f;
    static std::vector<std::pair<Place*, float>> about;
    static std::vector<int> about_at;
    about.clear();
    about_at.clear();
    for (int z = z0; z < z1; ++z) {
        for (int x = x0; x < x1; ++x) {
            const float px = (x + 0.5f) * kPlace - a[0], pz = (z + 0.5f) * kPlace - a[2];
            const float t = len > 1e-6f ? std::max(0.0f, std::min(1.0f, (px * ux + pz * uz) / len)) : 0.0f;
            const float ox = px - ux * t, oz = pz - uz * t, off = std::sqrt(ox * ox + oz * oz);
            if (off > reach) {
                continue;
            }
            Place& p = At(x, z);
            const float low = low_a + (low_b - low_a) * t;
            if (p.land <= kNoLand || low < p.land - 0.6f) {
                continue;
            }
            const float under = p.land - low, weighs = Smooth(-0.045f, -0.005f, under);
            if (weighs <= 0.0f) {
                continue;
            }
            if (off < round + edge) {
                // (its underside is round)
                const float side = std::min(1.0f, off / round);
                const float to = std::min(kDeepest, std::max(least * weighs, under * soft)) * (1.0f - 0.25f * side * side * side) * Smooth(round + edge, round * 0.8f, off);
                const float more = to - p.deep;
                if (more > 0.0004f) {
                    p.deep = to;
                    dug += more;
                    hardest = std::max(hardest, more);
                    Touch(ground, Down((float)x / kTile), Down((float)z / kTile));
                }
            } else {
                const float ahead = speed > 0.3f ? 0.5f - 0.5f * (ox * way[0] + oz * way[2]) / (off * speed) : 0.5f;
                const float along = std::min(1.0f, (off - round - edge) / rim);
                const float much = (0.35f + 0.65f * ahead) * (1.0f - along) * Smooth(0.0f, 0.25f, along + 0.08f);
                about.push_back({&p, much});
                about_at.push_back(x);
                about_at.push_back(z);
                room += much;
            }
        }
    }
    if (dug <= 0.0f) {
        return;
    }
    // (a part of it packs together)
    const float each = room > 0.0f ? 0.8f * dug / room : 0.0f;
    for (size_t i = 0; i < about.size(); ++i) {
        const float to = std::max(-0.05f, about[i].first->deep - std::min(0.03f, each * about[i].second));
        if (to < about[i].first->deep) {
            about[i].first->deep = to;
            Touch(ground, Down((float)about_at[i * 2] / kTile), Down((float)about_at[i * 2 + 1] / kTile));
        }
    }
    if (hardest > 0.0015f) {
        for (int z = Down((float)z0 / kTile); z <= Down((float)(z1 - 1) / kTile); ++z) {
            for (int x = Down((float)x0 / kTile); x <= Down((float)(x1 - 1) / kTile); ++x) {
                TileAt(x, z).slides = std::max(TileAt(x, z).slides, now_ + 1.0);
            }
        }
    }
    // (what a quick foot pushes away flies: dry sand only)
    const float quick = length(way), dry = Smooth(kDamp, kDry, TileAt(Down((a[0] + b[0]) * 0.5f / (kTile * kPlace)), Down((a[2] + b[2]) * 0.5f / (kTile * kPlace))).stands);
    if (dug > 0.25f && quick > 1.8f && dry > 0.3f && thrown_.size() < 48) {
        SnowGround::Puff f;
        f.at = (a + b) * 0.5f;
        f.at[1] = std::max(std::min(low_a, low_b), ground.Land(f.at[0], f.at[2])) + 0.02f;
        f.way = way * 0.7f;
        f.much = std::min(1.0f, dug / 2.5f) * std::min(1.2f, quick / 5.0f) * dry * soft;
        f.color = color_;
        thrown_.push_back(f);
    }
}

void SandGround::Tread(SceneGraph* scenegraph, const SnowGround& ground, const vec3& eye) {
    Terrain& terrain = scenegraph->terrain_object_->terrain_;
    for (Object* o : scenegraph->movement_objects_) {
        MovementObject* mo = (MovementObject*)o;
        if (distance_squared(mo->position, eye) > kTracks * kTracks || !mo->visible || mo->rigged_object() == NULL) {
            continue;
        }
        const float under = ground.Land(mo->position[0], mo->position[2]);
        if (under == kNoLand || std::fabs(mo->position[1] - under) > 3.0f) {
            continue;
        }
        const float soft = Smooth(0.25f, 0.8f, terrain.SampleWeightMapAtPoint(mo->position)[3]);
        if (soft <= 0.0f) {
            continue;
        }
        const float wide = terrain.Wide(), u = mo->position[0] / wide + 0.5f, v = mo->position[2] / wide + 0.5f;
        color_ = Terrain::MapColor(terrain.color_bitmap, u, v).xyz();
        for (int k = 0; k < 3; ++k) {
            color_[k] = std::pow(color_[k], 2.2f);
        }
        Weather::EachBodyPart(mo, [&](const vec3& a, const vec3& b, float wide, float thick, const vec3& way) {
            const float low = std::min(a[1], b[1]) - thick;
            const vec3 mid = (a + b) * 0.5f;
            if (low < ground.Land(mid[0], mid[2]) + 0.12f) {
                Press(ground, a, b, wide, a[1] - thick, b[1] - thick, way, soft);
            }
        });
    }
}

bool SandGround::Gives(const vec3& at) const {
    if (!sand_ || land_of_ == nullptr) {
        return false;
    }
    const Terrain& terrain = ((const TerrainObject*)land_of_)->terrain_;
    const float u = at[0] / terrain.Wide() + 0.5f, v = at[2] / terrain.Wide() + 0.5f;
    if (u < 0.0f || v < 0.0f || u > 1.0f || v > 1.0f) {
        return false;
    }
    const vec3 w = Terrain::MapColor(terrain.weight_bitmap, u, v).xyz();
    return w[0] + w[1] + w[2] < 0.6f;
}

// Water runs over it: smooth again in a moment. Else the wind fills it, and rain
void SandGround::Wear(int x, int z) {
    Tile& tile = TileAt(x, z);
    const float past = (float)(now_ - tile.seen), wide = kTile * kPlace;
    // (how high the water comes, at its corners)
    float top[4];
    bool washed = false;
    for (int k = 0; k < 4; ++k) {
        top[k] = Water::Washes((x + (k & 1)) * wide, (z + (k >> 1)) * wide);
        washed = washed || top[k] > kNoLand;
    }
    const Weather::Air& air = Weather::Now();
    const float wind = std::sqrt(air.steady[0] * air.steady[0] + air.steady[1] * air.steady[1]);
    const float left = std::exp(-past * (1.0f / 600.0f + wind * wind / 70.0f + air.rain / 80.0f)), under = std::exp(-past * 3.2f);
    if (!washed && past < 1.0f) {
        return;  // (too little to be sent again)
    }
    tile.seen = now_;
    bool any = false;
    for (int b = 0; b < kTile; ++b) {
        for (int a = 0; a < kTile; ++a) {
            Place& p = At(x * kTile + a, z * kTile + b);
            if (p.deep == 0.0f) {
                continue;
            }
            const float u = (a + 0.5f) / kTile, v = (b + 0.5f) / kTile;
            const float water = washed ? (top[0] * (1.0f - u) + top[1] * u) * (1.0f - v) + (top[2] * (1.0f - u) + top[3] * u) * v : kNoLand;
            const float before = p.deep;
            p.deep *= water > p.land + 0.004f ? under : left;
            if (std::fabs(p.deep) < 0.0008f) {
                p.deep = 0.0f;
            } else {
                any = true;
            }
            tile.changed = tile.changed || p.deep != before;
        }
    }
    tile.trodden = any;
}

void SandGround::Send() {
    Textures* textures = Textures::Instance();
    static std::vector<float> data;
    if (!map_.valid()) {
        map_ = textures->makeRectangularTexture(kSide, kSide, GL_RGBA32F, GL_RGBA);
        for (GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) {
            textures->SetSamplingParameter(map_, wrap, GL_REPEAT);
        }
        textures->SetSamplingParameter(map_, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        textures->SetSamplingParameter(map_, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        textures->SetTextureName(map_, "Weather::Sand");
        data.assign((size_t)kSide * kSide * 4, 0.0f);
        textures->UpdatePart(map_, 0, 0, kSide, kSide, data.data());
    }
    data.resize((size_t)kTile * kTile * 4);
    for (int z = 0; z < kTiles; ++z) {
        for (int x = 0; x < kTiles; ++x) {
            Tile& tile = TileAt(x, z);
            if (!tile.changed) {
                continue;
            }
            tile.changed = false;
            for (int b = 0; b < kTile; ++b) {
                const Place* row = &At(x * kTile, z * kTile + b);
                for (int a = 0; a < kTile; ++a) {
                    float* to = &data[((size_t)b * kTile + a) * 4];
                    to[0] = row[a].deep;
                    to[1] = row[a].land;
                    to[2] = tile.trodden ? 1.0f : 0.0f;
                    to[3] = 0.0f;
                }
            }
            textures->UpdatePart(map_, x * kTile, z * kTile, kTile, kTile, data.data());
        }
    }
}

void SandGround::Update(SceneGraph* scenegraph, const SnowGround& ground, const vec3& eye, float seconds) {
    const TerrainObject* land = scenegraph->terrain_object_;
    if (land != land_of_) {
        land_of_ = land;
        sand_ = false;
        if (land != NULL && !land->terrain_info().minimal) {
            const std::vector<DetailMapInfo>& layers = land->terrain_.detail_maps_info;
            sand_ = layers.size() > 3 && layers[3].materialpath.find("/sand.xml") != std::string::npos;
        }
        if (sand_) {
            places_.assign((size_t)kSide * kSide, Place());
            tiles_.assign((size_t)kTiles * kTiles, Tile());
            for (Tile& tile : tiles_) {
                tile.changed = map_.valid();
            }
            sunk_ = -1;
            left_.clear();
        }
    }
    shown_.clear();
    thrown_.clear();
    if (!sand_ || !ground.HasLand()) {
        return;
    }
    if (Water::Found() != sunk_ && Water::Found() > 0) {
        sunk_ = Water::Found();
        Sink(scenegraph->terrain_object_);
    }
    PROFILER_ZONE(g_profiler_ctx, "Sand");
    now_ += seconds;
    Follow(ground, eye);
    if (seconds > 0.0f) {
        if (Weather::Now().deep < 0.1f) {  // (else it is the snow that is trodden)
            Tread(scenegraph, ground, eye);
        }
        for (int n = std::max(1, std::min(4, (int)(seconds * 120.0f + 0.5f))); n > 0; --n) {
            for (int k = 0; k < kTiles * kTiles; ++k) {
                const int x = x_ + k % kTiles, z = z_ + k / kTiles;
                if (TileAt(x, z).slides > now_) {
                    Slide(ground, x, z);
                }
            }
        }
        for (int k = 0, worn = 0; k < kTiles * kTiles && worn < kWorn; ++k) {
            next_ = (next_ + 1) % (kTiles * kTiles);
            const int x = x_ + next_ % kTiles, z = z_ + next_ / kTiles;
            if (TileAt(x, z).trodden) {
                Wear(x, z);
                ++worn;
            }
        }
    }
    Send();
    // (one tile in from the map's edge: a tile's corners need its neighbours)
    for (int k = 0; k < (kTiles - 2) * (kTiles - 2); ++k) {
        const int x = x_ + 1 + k % (kTiles - 2), z = z_ + 1 + k / (kTiles - 2);
        if (TileAt(x, z).trodden) {
            shown_.push_back(vec2(x * kTile * kPlace, z * kTile * kPlace));
        }
    }
    Textures::Instance()->bindTexture(map_, TEX_SAND);
    Textures::Instance()->PinUnit(TEX_SAND, true);
}

vec4 SandGround::Map() const {
    const float half = 0.5f * kSide * kPlace;
    return sand_ && map_.valid() ? vec4(x_ * kTile * kPlace + half, z_ * kTile * kPlace + half, 1.0f / (kSide * kPlace), half - kTile * kPlace) : vec4(0.0f);
}

void SandGround::SetCut() const {
    Shaders::Instance()->SetUniformVec4("sand_shell", Map());
    Textures::Instance()->bindTexture(map_, TEX_SAND);
}

// Each tile kTile squares across and one more on every side: over the land's edge, that no gap opens between them
void SandGround::DrawShell() const {
    static VBOContainer corners, faces;
    static VertexLayout layout;
    static const int kAcross = kTile + 2, kEach = kAcross * kAcross * 6;
    Shaders* shaders = Shaders::Instance();
    if (layout.Count() == 0) {
        std::vector<GLfloat> c;
        std::vector<GLuint> f;
        for (int n = 0; n < kMost; ++n) {
            const GLuint first = (GLuint)(c.size() / 3);
            for (int z = -1; z <= kTile + 1; ++z) {
                for (int x = -1; x <= kTile + 1; ++x) {
                    c.insert(c.end(), {(GLfloat)x, (GLfloat)n, (GLfloat)z});
                }
            }
            for (int z = 0; z < kAcross; ++z) {
                for (int x = 0; x < kAcross; ++x) {
                    const GLuint a = first + z * (kAcross + 1) + x, b = a + kAcross + 1;
                    for (GLuint i : {a, b, a + 1, a + 1, b, b + 1}) {
                        f.push_back(i);
                    }
                }
            }
        }
        corners.Fill(kVBOFloat | kVBOStatic, (GLuint)(c.size() * sizeof(GLfloat)), c.data());
        faces.Fill(kVBOElement | kVBOStatic, (GLuint)(f.size() * sizeof(GLuint)), f.data());
        layout.Add("vertex_attrib", 0, 3);
    }
    Graphics* graphics = Graphics::Instance();
    const int shader = shaders->bound_program;
    SetCut();
    shaders->SetUniformVec2("sand_land", vec2(1.0f / ((TerrainObject*)land_of_)->terrain_.Wide(), kPlace));
    for (size_t from = 0; from < shown_.size(); from += kMost) {
        const int many = (int)std::min(shown_.size() - from, (size_t)kMost);
        std::vector<vec4> tiles(kMost, vec4(0.0f));
        for (int i = 0; i < many; ++i) {
            tiles[i] = vec4(shown_[from + i][0], shown_[from + i][1], 0.0f, 0.0f);
        }
        shaders->SetUniformVec4Array("sand_tiles", tiles);
        VBOContainer* vbos[1] = {&corners};
        graphics->BeginVertexLayout(layout, shader, vbos, faces.id());
        graphics->DrawElements(GL_TRIANGLES, many * kEach, GL_UNSIGNED_INT, 0);
        graphics->EndVertexLayout();
    }
    graphics->ResetVertexAttribArrays();
}
