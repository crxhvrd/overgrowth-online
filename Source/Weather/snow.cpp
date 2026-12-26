// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
#include "snow.h"
#include "air.h"
#include "bodyparts.h"
#include "falling.h"

#include <Graphics/graphics.h>
#include <Graphics/model.h>
#include <Graphics/models.h>
#include <Graphics/shaders.h>
#include <Graphics/textures.h>
#include <Graphics/vbocontainer.h>
#include <Internal/profiler.h>
#include <Internal/timer.h>
#include <Logging/logdata.h>
#include <Main/scenegraph.h>
#include <Math/vec3math.h>
#include <Objects/movementobject.h>
#include <Objects/envobject.h>
#include <Objects/terrainobject.h>
#include <Physics/bulletworld.h>
#include <Threading/job_system.h>
#include <Water/water.h>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace {

const float kSquare = 4.0f;         // metres: the land's triangles by where they are
const int kRows = 12;               // of the map seen to a frame
const int kAgain = 32, kAgainIce = 16;  // ... made anew a frame (of the far one: half as many); as ice grows or melts
const int kShell = 500;             // the mesh: squares across
const float kShellStep = 0.05f;     // ... metres each (its edge is 12.5 metres off: envobject.vert, snow_out). The far one: kFarPlace each
const float kNoLand = -10000.0f;
const float kTracks = 18.0f;        // who treads is looked for this far off
const float kFlat = 0.10f;          // what is left of it, trodden (weather_snow.glsl's too)

// (`from` may be the larger one)
float Smooth(float from, float to, float x) {
    x = std::max(0.0f, std::min(1.0f, (x - from) / (to - from)));
    return x * x * (3.0f - 2.0f * x);
}

int Down(float x) { return (int)std::floor(x); }

}  // namespace

void SnowGround::Clear() {
    if (map_.valid()) {
        Textures::Instance()->PinUnit(TEX_SNOW, false);
        Textures::Instance()->PinUnit(TEX_SNOW_FAR, false);
    }
    *this = SnowGround();
}

// The land's own triangles as it is drawn: its height map is finer than that, and the snow would sink into it or float over it
void SnowGround::FindLand(SceneGraph* scenegraph) {
    const TerrainObject* land = scenegraph->terrain_object_;
    if (land == land_of_) {
        return;
    }
    land_of_ = land;
    ready_ = far_ready_ = coming_ = false;
    near_left_ = far_left_ = 0;
    roof_state_ = 0;
    corners_.clear();
    near_.clear();
    if (land == NULL || land->terrain_info().minimal) {
        return;
    }
    float far = 1.0f;
    for (const auto* patches : {&land->terrain_.terrain_patches, &land->terrain_.edge_terrain_patches}) {
        for (const Model& m : *patches) {
            for (size_t i = 0; i + 2 < m.faces.size(); i += 3) {
                for (int k = 0; k < 3; ++k) {
                    const float* v = &m.vertices[m.faces[i + k] * 3];
                    corners_.insert(corners_.end(), v, v + 3);
                    far = std::max(far, std::max(std::fabs(v[0]), std::fabs(v[2])));
                }
            }
        }
    }
    land_from_ = -(std::ceil(far / kSquare) + 1.0f) * kSquare;
    squares_ = (int)(-2.0f * land_from_ / kSquare);
    near_.resize((size_t)squares_ * squares_);
    for (size_t t = 0; t < corners_.size() / 9; ++t) {
        const float* c = &corners_[t * 9];
        const int x0 = Down((std::min(c[0], std::min(c[3], c[6])) - land_from_) / kSquare), x1 = Down((std::max(c[0], std::max(c[3], c[6])) - land_from_) / kSquare);
        const int z0 = Down((std::min(c[2], std::min(c[5], c[8])) - land_from_) / kSquare), z1 = Down((std::max(c[2], std::max(c[5], c[8])) - land_from_) / kSquare);
        for (int z = std::max(0, z0); z <= std::min(squares_ - 1, z1); ++z) {
            for (int x = std::max(0, x0); x <= std::min(squares_ - 1, x1); ++x) {
                near_[(size_t)z * squares_ + x].push_back((int)t);
            }
        }
    }
    LOGI << "Snow: " << corners_.size() / 9 << " triangles of land" << std::endl;
}

// How much of the snow comes down at a place, between the middles of Falling's cells; `top`: what stands highest there
// What stands on the land, metre by metre: rocks and what else is solid, but for the trees (their crowns are Falling's). Each such metre is
// looked at from above once a level, the nearest first, a millisecond a frame
void SnowGround::FindRoofs(SceneGraph* scenegraph, const vec3& eye) {
    if (roof_state_ == 0 || roofs_of_ != scenegraph->visible_static_meshes_.size()) {
        roofs_of_ = scenegraph->visible_static_meshes_.size();
        roofs_ = squares_ * (int)kSquare;
        roof_.assign((size_t)roofs_ * roofs_, Roof());
        roof_order_.clear();
        fires_.clear();
        for (const EnvObject* eo : scenegraph->visible_static_meshes_) {
            if (eo->obj_file.find("camp/fire_wood_hot") != std::string::npos) {
                fires_.push_back(eo->GetTranslation());
            }
            // (Forest/: the trees; but the fallen logs and stumps there lie under the snow like rocks do)
            const bool tree = eo->obj_file.find("Forest/") != std::string::npos && eo->obj_file.find("_mossy.") == std::string::npos && eo->obj_file.find("_rotting.") == std::string::npos;
            if (eo->bullet_object_ == NULL || eo->sphere_radius_ < 0.5f || tree) {
                continue;
            }
            const Model& model = Models::Instance()->GetModel(eo->model_id_);
            const mat4 t = eo->GetTransform();
            float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
            for (int i = 0; i < 8; ++i) {
                const vec3 c = t * vec3((i & 1) ? model.max_coords[0] : model.min_coords[0], (i & 2) ? model.max_coords[1] : model.min_coords[1], (i & 4) ? model.max_coords[2] : model.min_coords[2]);
                for (int k = 0; k < 2; ++k) {
                    lo[k] = std::min(lo[k], c[k * 2]);
                    hi[k] = std::max(hi[k], c[k * 2]);
                }
            }
            const int x0 = std::max(0, Down(lo[0] - land_from_)), x1 = std::min(roofs_ - 1, Down(hi[0] - land_from_));
            const int z0 = std::max(0, Down(lo[1] - land_from_)), z1 = std::min(roofs_ - 1, Down(hi[1] - land_from_));
            if (x1 - x0 > 300 || z1 - z0 > 300) {
                continue;  // (the land's own skirts and such)
            }
            for (int z = z0; z <= z1; ++z) {
                for (int x = x0; x <= x1; ++x) {
                    Roof& r = roof_[(size_t)z * roofs_ + x];
                    if (r.top == kNoLand) {
                        r.top = kNoLand * 2.0f;
                        roof_order_.push_back(z * roofs_ + x);
                    }
                }
            }
        }
        const float ex = eye[0] - land_from_, ez = eye[2] - land_from_;
        const int across = roofs_;
        std::sort(roof_order_.begin(), roof_order_.end(), [=](int a, int b) {
            const float ax = a % across - ex, az = a / across - ez, bx = b % across - ex, bz = b / across - ez;
            return ax * ax + az * az < bx * bx + bz * bz;
        });
        roof_next_ = 0;
        roof_state_ = 1;
    }
    if (roof_state_ != 1) {
        return;
    }
    PROFILER_ZONE(g_profiler_ctx, "Snow: what stands on the land");
    const auto from = std::chrono::steady_clock::now();
    while (roof_next_ < roof_order_.size()) {
        const int i = roof_order_[roof_next_++], x = i % roofs_, z = i / roofs_;
        Roof& r = roof_[i];
        Place land = {0.0f, kNoLand, 1.0f, 0.0f};
        const int wx = x + Down(land_from_ + 0.5f), wz = z + Down(land_from_ + 0.5f);
        Heights(wx, wz, wx + 1, wz + 1, 1.0f, &land, 1);
        r.top = kNoLand;
        if (land.land > kNoLand) {
            const vec3 at(wx + 0.5f, land.land, wz + 0.5f);
            vec3 hit;
            if (scenegraph->bullet_world_->CheckRayCollision(at + vec3(0.0f, 90.0f, 0.0f), at - vec3(0.0f, 1.0f, 0.0f), &hit) != NULL && hit[1] > land.land + 0.5f) {
                r.top = hit[1];
            }
        }
        if ((roof_next_ & 15) == 0 && std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - from).count() > 1.0f) {
            return;
        }
    }
    // (snow blows in under it some way: the less the farther from the open)
    // (by several threads: 20 ms of one frame, a while after a level had begun)
    const int far_in = 4;
    Jobs::ParallelFor((int)roof_order_.size(), 1024, [&](int begin, int end) {
    for (int n = begin; n < end; ++n) {
        const int i = roof_order_[n];
        Roof& r = roof_[i];
        if (r.top <= kNoLand) {
            continue;
        }
        const int x = i % roofs_, z = i / roofs_;
        float open = (float)far_in + 1.0f;
        for (int b = -far_in; b <= far_in; ++b) {
            for (int a = -far_in; a <= far_in; ++a) {
                const int nx = x + a, nz = z + b;
                if (nx < 0 || nz < 0 || nx >= roofs_ || nz >= roofs_ || roof_[(size_t)nz * roofs_ + nx].top <= kNoLand) {
                    open = std::min(open, std::sqrt((float)(a * a + b * b)));
                }
            }
        }
        r.gets = 1.0f - 0.90f * Smooth(1.0f, 4.2f, open);
    }
    });
    // (its edge went by the metres' corners: evened out, twice)
    std::vector<float> even(roof_order_.size());
    for (int pass = 0; pass < 2; ++pass) {
        Jobs::ParallelFor((int)roof_order_.size(), 2048, [&](int begin, int end) {
        for (int k = begin; k < end; ++k) {
            const int x = roof_order_[k] % roofs_, z = roof_order_[k] / roofs_;
            float sum = 0.0f, all = 0.0f;
            for (int b = std::max(0, z - 1); b <= std::min(roofs_ - 1, z + 1); ++b) {
                for (int a = std::max(0, x - 1); a <= std::min(roofs_ - 1, x + 1); ++a) {
                    const float part = (a == x ? 2.0f : 1.0f) * (b == z ? 2.0f : 1.0f);
                    sum += part * roof_[(size_t)b * roofs_ + a].gets;
                    all += part;
                }
            }
            even[k] = sum / all;
        }
        });
        for (size_t k = 0; k < roof_order_.size(); ++k) {
            roof_[roof_order_[k]].gets = even[k];
        }
    }
    roof_order_.clear();
    roof_order_.shrink_to_fit();
    roof_state_ = 2;
}

// How much of the snow comes down at the places of a part of a map, and how high what stands there is: the same near by and far off, or
// it would be seen to change as one comes near (user 12-23)
void SnowGround::Cover(int x0, int z0, int x1, int z1, float place, Place* places, int side, const Falling& over) const {
    const auto at = [=](int x, int z) -> Place& { return places[(size_t)(z & (side - 1)) * side + (x & (side - 1))]; };
    for (int z = z0; z < z1; ++z) {
        for (int x = x0; x < x1; ++x) {
            Place& p = at(x, z);
            p.gets = p.land > kNoLand ? 1.0f : 0.0f;
            p.top = p.land;
            float ice;
            if (p.land > kNoLand && Water::Under((x + 0.5f) * place, (z + 0.5f) * place, p.land, &ice)) {
                // (on the ice; the wind takes much of it. The thinner the ice the less: it goes with it, and doesn't vanish)
                p.gets = ice > kNoLand ? 0.55f * Smooth(Water::kCarries, 0.13f, Water::Ice((x + 0.5f) * place, (z + 0.5f) * place)) : 0.0f;
                p.top = p.land = std::max(p.land, ice);
                continue;
            }
            // (a brook runs on in winter: what falls into it is gone, and it lies the thinner the nearer the water. It lay on its bed as on
            // dry land, higher than the water, which came out in one's footprints, user 12-25)
            float lies = 1.0f;
            if (p.land > kNoLand) {
                const float bx = (x + 0.5f) * place, bz = (z + 0.5f) * place, level = Water::Brook(bx, bz);
                if (level > kNoLand) {
                    p.gets = lies = Smooth(0.01f, 0.20f, p.land - level + 0.035f * std::sin(bx * 2.3f + 1.4f * std::sin(bz * 1.7f)));
                }
            }
            if (roof_state_ != 2 || p.land <= kNoLand) {
                continue;
            }
            // (drifted: no straight edges)
            const float wx = (x + 0.5f) * place, wz = (z + 0.5f) * place;
            const float fx = wx - land_from_ - 0.5f + 0.30f * std::sin(wz * 1.9f + wx * 0.6f) + 0.14f * std::sin(wz * 4.7f - wx * 1.3f);
            const float fz = wz - land_from_ - 0.5f + 0.30f * std::sin(wx * 1.7f - wz * 0.5f + 2.0f) + 0.14f * std::sin(wx * 5.1f + wz * 1.1f);
            const int cx = Down(fx), cz = Down(fz);
            if (cx < 0 || cz < 0 || cx + 1 >= roofs_ || cz + 1 >= roofs_) {
                continue;
            }
            float gets = 0.0f, top = 0.0f;
            for (int k = 0; k < 4; ++k) {
                const Roof& r = roof_[(size_t)(cz + (k >> 1)) * roofs_ + cx + (k & 1)];
                const float part = ((k & 1) ? fx - cx : 1.0f - (fx - cx)) * ((k >> 1) ? fz - cz : 1.0f - (fz - cz));
                gets += part * r.gets;
                top += part * std::max(p.land, r.top);
            }
            p.gets = gets * lies;
            p.top = top;
        }
    }
    over.EachCrown([&](const vec3& middle, const vec3& half, bool bare) {
        const float keeps = bare ? 0.18f : 0.75f;  // (twigs, or needles)
        const int cx0 = std::max(x0, Down((middle[0] - half[0]) / place)), cx1 = std::min(x1, Down((middle[0] + half[0]) / place) + 1);
        const int cz0 = std::max(z0, Down((middle[2] - half[2]) / place)), cz1 = std::min(z1, Down((middle[2] + half[2]) / place) + 1);
        for (int z = cz0; z < cz1; ++z) {
            for (int x = cx0; x < cx1; ++x) {
                const float dx = ((x + 0.5f) * place - middle[0]) / half[0], dz = ((z + 0.5f) * place - middle[2]) / half[2], out = dx * dx + dz * dz;
                Place& p = at(x, z);
                if (out < 1.0f && p.land < middle[1]) {
                    p.gets = std::min(p.gets, 1.0f - keeps * (0.82f - 0.35f * out) * Smooth(1.0f, 0.7f, out));
                }
            }
        }
    });
    const float warm = 3.0f;
    for (const vec3& fire : fires_) {
        for (int z = std::max(z0, Down((fire[2] - warm) / place)); z < std::min(z1, Down((fire[2] + warm) / place) + 1); ++z) {
            for (int x = std::max(x0, Down((fire[0] - warm) / place)); x < std::min(x1, Down((fire[0] + warm) / place) + 1); ++x) {
                const float dx = (x + 0.5f) * place - fire[0], dz = (z + 0.5f) * place - fire[2], turn = std::atan2(dz, dx);
                Place& p = at(x, z);
                if (std::fabs(p.land - fire[1]) < 2.0f) {
                    p.gets = std::min(p.gets, Smooth(1.35f, 2.6f, std::sqrt(dx * dx + dz * dz) + 0.16f * std::sin(turn * 3.0f + 1.0f) + 0.09f * std::sin(turn * 7.0f)));
                }
            }
        }
    }
}

float SnowGround::Land(float x, float z) const {
    const int sx = Down((x - land_from_) / kSquare), sz = Down((z - land_from_) / kSquare);
    float best = kNoLand;
    if (corners_.empty() || sx < 0 || sz < 0 || sx >= squares_ || sz >= squares_) {
        return best;
    }
    for (int t : near_[(size_t)sz * squares_ + sx]) {
        const float* c = &corners_[(size_t)t * 9];
        const float ux = c[3] - c[0], uz = c[5] - c[2], vx = c[6] - c[0], vz = c[8] - c[2], area = ux * vz - uz * vx;
        if (std::fabs(area) < 1e-8f) {
            continue;
        }
        const float px = x - c[0], pz = z - c[2], u = (px * vz - pz * vx) / area, v = (ux * pz - uz * px) / area;
        if (u >= -1e-3f && v >= -1e-3f && u + v <= 1.001f) {
            best = std::max(best, c[1] + (c[4] - c[1]) * u + (c[7] - c[1]) * v);
        }
    }
    return best;
}

void SnowGround::Lands(int side, float from, float place, float* to) const {
    std::fill(to, to + (size_t)side * side, kNoLand);
    Jobs::ParallelFor(side, 32, [&](int begin, int end) {
        for (int z = begin; z < end; ++z) {
            for (int x = 0; x < side; ++x) {
                to[(size_t)z * side + x] = Land(from + (x + 0.5f) * place, from + (z + 0.5f) * place);
            }
        }
    });
}

void SnowGround::LandOf(int x, int z, int side, float place, float* to) const {
    Place places[64 * 64];
    for (int i = 0; i < side * side; ++i) {
        places[i].land = kNoLand;
    }
    if (!corners_.empty()) {
        Heights(x, z, x + side, z + side, place, places, side);
    }
    for (int b = 0; b < side; ++b) {
        for (int a = 0; a < side; ++a) {
            to[b * side + a] = places[(size_t)((z + b) & (side - 1)) * side + ((x + a) & (side - 1))].land;
        }
    }
}

void SnowGround::Heights(int x0, int z0, int x1, int z1, float place, Place* places, int side) const {
    const int sx0 = std::max(0, Down((x0 * place - land_from_) / kSquare)), sx1 = std::min(squares_ - 1, Down((x1 * place - land_from_) / kSquare));
    const int sz0 = std::max(0, Down((z0 * place - land_from_) / kSquare)), sz1 = std::min(squares_ - 1, Down((z1 * place - land_from_) / kSquare));
    for (int sz = sz0; sz <= sz1; ++sz) {
        for (int sx = sx0; sx <= sx1; ++sx) {
            // (each square its own part of a triangle that lies over several)
            const float left = land_from_ + sx * kSquare, near_side = land_from_ + sz * kSquare;
            const int ax = std::max(x0, (int)std::ceil(left / place - 0.5f)), bx = std::min(x1, (int)std::ceil((left + kSquare) / place - 0.5f));
            const int az = std::max(z0, (int)std::ceil(near_side / place - 0.5f)), bz = std::min(z1, (int)std::ceil((near_side + kSquare) / place - 0.5f));
            for (int t : near_[(size_t)sz * squares_ + sx]) {
                const float* c = &corners_[(size_t)t * 9];
                const float ux = c[3] - c[0], uz = c[5] - c[2], vx = c[6] - c[0], vz = c[8] - c[2], area = ux * vz - uz * vx;
                if (std::fabs(area) < 1e-8f) {
                    continue;
                }
                const int tx0 = std::max(ax, Down(std::min(c[0], std::min(c[3], c[6])) / place - 0.5f)), tx1 = std::min(bx, Down(std::max(c[0], std::max(c[3], c[6])) / place + 1.5f));
                const int tz0 = std::max(az, Down(std::min(c[2], std::min(c[5], c[8])) / place - 0.5f)), tz1 = std::min(bz, Down(std::max(c[2], std::max(c[5], c[8])) / place + 1.5f));
                for (int z = tz0; z < tz1; ++z) {
                    for (int x = tx0; x < tx1; ++x) {
                        const float px = (x + 0.5f) * place - c[0], pz = (z + 0.5f) * place - c[2];
                        const float u = (px * vz - pz * vx) / area, v = (ux * pz - uz * px) / area;
                        if (u >= -1e-3f && v >= -1e-3f && u + v <= 1.001f) {
                            Place& p = places[(size_t)(z & (side - 1)) * side + (x & (side - 1))];
                            p.land = std::max(p.land, c[1] + (c[4] - c[1]) * u + (c[7] - c[1]) * v);
                        }
                    }
                }
            }
        }
    }
}

void SnowGround::Fill(int x0, int z0, int x1, int z1, const Falling& over, bool keep) {
    if (x0 >= x1 || z0 >= z1) {
        return;
    }
    for (int z = z0; z < z1; ++z) {
        for (int x = x0; x < x1; ++x) {
            Place& p = At(x, z);
            p.pressed = keep ? p.pressed : 0.0f;
            p.land = kNoLand;
        }
    }
    Heights(x0, z0, x1, z1, kPlace, places_.data(), kSide);
    Cover(x0, z0, x1, z1, kPlace, places_.data(), kSide, over);
    parts_.push_back({x0, z0, x1 - x0, z1 - z0});
}

// Far off nobody treads
void SnowGround::FarFill(int x0, int z0, int x1, int z1, const Falling& over) {
    if (x0 >= x1 || z0 >= z1) {
        return;
    }
    const auto at = [this](int x, int z) -> Place& { return far_places_[(size_t)(z & (kFarSide - 1)) * kFarSide + (x & (kFarSide - 1))]; };
    for (int z = z0; z < z1; ++z) {
        for (int x = x0; x < x1; ++x) {
            at(x, z) = {0.0f, kNoLand, 1.0f, kNoLand};
        }
    }
    Heights(x0, z0, x1, z1, kFarPlace, far_places_.data(), kFarSide);
    Cover(x0, z0, x1, z1, kFarPlace, far_places_.data(), kFarSide, over);
    far_parts_.push_back({x0, z0, x1 - x0, z1 - z0});
}

// What has to be made anew (the ice has grown or melted, the roofs are known), and all of it when snow begins to lie: some rows a frame. At
// once it was a frame of 40 ms, every three seconds as long as a lake froze or melted
void SnowGround::Again(const Falling& over) {
    if (near_left_ <= 0 && far_left_ <= 0) {
        return;
    }
    PROFILER_ZONE(g_profiler_ctx, "Snow: some of it again");
    const int rows = only_ice_ ? kAgainIce : kAgain;
    // (of the ice's doing: only where there is water)
    const auto dry = [this](int x0, int z0, int wide, int high, float place) {
        const int each = std::max(1, (int)(0.6f / place));
        float top;
        for (int z = z0; only_ice_ && z < z0 + high; z += each) {
            for (int x = x0; x < x0 + wide; x += each) {
                if (Water::Under((x + 0.5f) * place, (z + 0.5f) * place, kNoLand, &top)) {
                    return false;
                }
            }
        }
        return only_ice_;
    };
    for (int left = std::min(near_left_, rows); left > 0;) {
        const int z = z_ + ((near_row_ - z_) & (kSide - 1)), run = std::min(left, z_ + kSide - z);
        if (!dry(x_, z, kSide, run, kPlace)) {
            Fill(x_, z, x_ + kSide, z + run, over, true);
        }
        near_row_ = (near_row_ + run) & (kSide - 1);
        near_left_ -= run;
        left -= run;
    }
    for (int left = std::min(far_left_, rows / 2); left > 0;) {
        const int z = far_z_ + ((far_row_ - far_z_) & (kFarSide - 1)), run = std::min(left, far_z_ + kFarSide - z);
        if (!dry(far_x_, z, kFarSide, run, kFarPlace)) {
            FarFill(far_x_, z, far_x_ + kFarSide, z + run, over);
        }
        far_row_ = (far_row_ + run) & (kFarSide - 1);
        far_left_ -= run;
        left -= run;
    }
}

void SnowGround::FarFollow(const vec3& eye, const Falling& over) {
    const int x = Down(eye[0] / kFarPlace) - kFarSide / 2, z = Down(eye[2] / kFarPlace) - kFarSide / 2;
    if (far_ready_ && ready_ && (crowns_of_ != over.Crowns() || roof_shown_ != roof_state_)) {
        crowns_of_ = over.Crowns();
        roof_shown_ = roof_state_;
        near_left_ = kSide;
        far_left_ = kFarSide;
        only_ice_ = false;
    }
    if (!far_ready_ || crowns_of_ != over.Crowns() || roof_shown_ != roof_state_ || std::abs(x - far_x_) >= kFarSide / 2 || std::abs(z - far_z_) >= kFarSide / 2) {
        far_x_ = x;
        far_z_ = z;
        crowns_of_ = over.Crowns();
        roof_shown_ = roof_state_;
        if (ready_) {
            // (from the land up again. Cover alone had the ice's top for land by now, over no water: full snow on it to twelve metres about the
            // camera and half of that past there, a circle to be seen, user 12-24)
            Fill(x_, z_, x_ + kSide, z_ + kSide, over, true);
        }
        FarFill(x, z, x + kFarSide, z + kFarSide, over);
        far_ready_ = true;
        return;
    }
    if (std::abs(x - far_x_) >= 4) {
        const int from = far_x_;
        far_x_ = x;
        x > from ? FarFill(from + kFarSide, far_z_, x + kFarSide, far_z_ + kFarSide, over) : FarFill(x, far_z_, from, far_z_ + kFarSide, over);
    }
    if (std::abs(z - far_z_) >= 4) {
        const int from = far_z_;
        far_z_ = z;
        z > from ? FarFill(far_x_, from + kFarSide, far_x_ + kFarSide, z + kFarSide, over) : FarFill(far_x_, z, far_x_ + kFarSide, from, over);
    }
}

// The map goes along with the camera: what comes in at one side goes where the other side's was
void SnowGround::Follow(const vec3& eye, const Falling& over) {
    const int x = Down(eye[0] / kPlace) - kSide / 2, z = Down(eye[2] / kPlace) - kSide / 2;
    if (!ready_ || std::abs(x - x_) >= kSide / 2 || std::abs(z - z_) >= kSide / 2) {
        x_ = x;
        z_ = z;
        Fill(x, z, x + kSide, z + kSide, over);
        settled_.assign(kSide, since_);
        ready_ = true;
        return;
    }
    // (some at a time)
    if (std::abs(x - x_) >= 8) {
        const int from = x_;
        x_ = x;
        x > from ? Fill(from + kSide, z_, x + kSide, z_ + kSide, over) : Fill(x, z_, from, z_ + kSide, over);
    }
    if (std::abs(z - z_) >= 8) {
        const int from = z_;
        z_ = z;
        z > from ? Fill(x_, from + kSide, x_ + kSide, z + kSide, over) : Fill(x_, z, x_ + kSide, from, over);
    }
}

// A few rows a frame: what falls fills the tracks
void SnowGround::Settle(float seconds) {
    since_ += seconds;
    for (int i = 0; i < kRows; ++i, row_ = (row_ + 1) & (kSide - 1)) {
        const int z = z_ + ((row_ - z_) & (kSide - 1));
        const float passed = (float)std::min(20.0, since_ - settled_[row_]);
        settled_[row_] = since_;
        // (full again in about two minutes of steady snow)
        const float fills = passed * falls_ / 130.0f;
        if (fills <= 0.0f) {
            continue;
        }
        bool changed = false;
        for (int x = x_; x < x_ + kSide; ++x) {
            Place& p = At(x, z);
            if (p.pressed > 0.0f) {
                p.pressed = std::max(0.0f, p.pressed - fills);
                changed = true;
            } else if (p.pressed < 0.0f) {
                p.pressed = std::min(0.0f, p.pressed + fills * 0.5f);
                changed = true;
            }
        }
        if (changed) {
            parts_.push_back({x_, z, kSide, 1});
        }
    }
}

// Something round from `a` to `b` whose underside is at `low_a` and `low_b` there: the snow under it goes down that far, and some of it up
// beside it, most of all the way it moves
void SnowGround::Press(const vec3& a, const vec3& b, float round, float low_a, float low_b, const vec3& way) {
    const float slide = 0.055f, rim = 0.09f, reach = round + slide + rim;  // (its walls fall in: no steeper than snow stands)
    const int x0 = std::max(x_, Down((std::min(a[0], b[0]) - reach) / kPlace)), x1 = std::min(x_ + kSide, Down((std::max(a[0], b[0]) + reach) / kPlace) + 1);
    const int z0 = std::max(z_, Down((std::min(a[2], b[2]) - reach) / kPlace)), z1 = std::min(z_ + kSide, Down((std::max(a[2], b[2]) + reach) / kPlace) + 1);
    if (x0 >= x1 || z0 >= z1) {
        return;
    }
    const float ux = b[0] - a[0], uz = b[2] - a[2], len = ux * ux + uz * uz;
    const float speed = std::sqrt(way[0] * way[0] + way[2] * way[2]);
    float moved = 0.0f;
    bool changed = false;
    for (int z = z0; z < z1; ++z) {
        for (int x = x0; x < x1; ++x) {
            Place& p = At(x, z);
            const float thick = deep_ * kDeepest * p.gets;
            if (thick < 0.012f) {
                continue;
            }
            const float px = (x + 0.5f) * kPlace - a[0], pz = (z + 0.5f) * kPlace - a[2];
            const float t = len > 1e-6f ? std::max(0.0f, std::min(1.0f, (px * ux + pz * uz) / len)) : 0.0f;
            const float ox = px - ux * t, oz = pz - uz * t, off = std::sqrt(ox * ox + oz * oz);
            if (off > reach) {
                continue;
            }
            const float low = low_a + (low_b - low_a) * t;
            const float down = (p.land + thick - low) / (thick * (1.0f - kFlat));  // (of the way to the ground, under its middle)
            if (down <= 0.0f || low < p.land - 0.6f) {
                continue;
            }
            if (off < round + slide) {
                // (its underside is round)
                const float side = std::min(1.0f, off / round), to = std::min(1.0f, down - side * side * side * 0.25f) * Smooth(round + slide, round * 0.75f, off);
                if (to > 0.0f && to > p.pressed) {
                    moved += to - p.pressed;
                    p.pressed = to;
                    changed = true;
                }
            } else if (p.pressed <= 0.0f) {
                const float ahead = speed > 0.3f ? 0.5f + 0.5f * (ox * way[0] + oz * way[2]) / (off * speed) : 0.5f;
                const float to = -std::min(1.0f, down) * (0.12f + 0.30f * ahead) * (1.0f - (off - round - slide) / rim);
                if (to < p.pressed) {
                    p.pressed = to;
                    changed = true;
                }
            }
        }
    }
    if (!changed) {
        return;
    }
    parts_.push_back({x0, z0, x1 - x0, z1 - z0});
    // (what a quick foot pushes away flies)
    const float quick = length(way);
    if (moved > 1.5f && quick > 1.8f && thrown_.size() < 48) {
        Puff f;
        f.at = (a + b) * 0.5f;
        f.at[1] = std::min(low_a, low_b) + 0.05f;
        f.way = way;
        f.much = std::min(1.0f, moved / 40.0f) * std::min(1.5f, quick / 5.0f) * std::min(1.0f, deep_ * 2.0f);
        thrown_.push_back(f);
    }
}

// Every part of a body lower than the snow's surface presses it down: feet as they are, and hands, backs, heads
void SnowGround::Tread(SceneGraph* scenegraph, const vec3& eye) {
    for (Object* o : scenegraph->movement_objects_) {
        MovementObject* mo = (MovementObject*)o;
        if (distance_squared(mo->position, eye) > kTracks * kTracks || !mo->visible || mo->rigged_object() == NULL) {
            continue;
        }
        const int px = Down(mo->position[0] / kPlace), pz = Down(mo->position[2] / kPlace);
        if (px <= x_ || pz <= z_ || px >= x_ + kSide || pz >= z_ + kSide || mo->position[1] - At(px, pz).land > 3.0f) {
            continue;
        }
        Weather::EachBodyPart(mo, [&](const vec3& a, const vec3& b, float wide, float thick, const vec3& way) {
            if (std::min(a[1], b[1]) - thick <= std::max(At(Down(a[0] / kPlace), Down(a[2] / kPlace)).land, At(Down(b[0] / kPlace), Down(b[2] / kPlace)).land) + kDeepest * 1.1f) {
                Press(a, b, wide, a[1] - thick, b[1] - thick, way);
            }
        });
    }
}

void SnowGround::Send(TextureRef& map, const std::vector<Place>& places, std::vector<Part>& parts, int side, const char* name) {
    Textures* textures = Textures::Instance();
    if (!map.valid()) {
        map = textures->makeRectangularTexture(side, side, GL_RGBA32F, GL_RGBA);
        for (GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) {
            textures->SetSamplingParameter(map, wrap, GL_REPEAT);
        }
        textures->SetSamplingParameter(map, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        textures->SetSamplingParameter(map, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        textures->SetTextureName(map, name);
    }
    // (rows one after the other as one part)
    static std::vector<float> data;
    for (size_t i = 0; i < parts.size();) {
        Part p = parts[i++];
        while (i < parts.size() && p.w == side && parts[i].w == side && parts[i].x == p.x && parts[i].h == 1 && parts[i].z == p.z + p.h) {
            ++p.h;
            ++i;
        }
        // (over the edges of the picture: up to four)
        for (int z = p.z; z < p.z + p.h;) {
            const int v = z & (side - 1), h = std::min(p.z + p.h - z, side - v);
            for (int x = p.x; x < p.x + p.w;) {
                const int u = x & (side - 1), w = std::min(p.x + p.w - x, side - u);
                data.resize((size_t)w * h * 4);
                for (int k = 0; k < h; ++k) {
                    memcpy(&data[(size_t)k * w * 4], &places[(size_t)(v + k) * side + u], (size_t)w * sizeof(Place));
                }
                textures->UpdatePart(map, u, v, w, h, data.data());
                x += w;
            }
            z += h;
        }
    }
    parts.clear();
}

void SnowGround::Update(SceneGraph* scenegraph, const Falling& over, const vec3& eye, float seconds) {
    const Weather::Air& air = Weather::Now();
    deep_ = air.deep;
    falls_ = air.snow;
    thrown_.clear();
    FindLand(scenegraph);
    if (!corners_.empty()) {
        FindRoofs(scenegraph, eye);
    }
    if (deep_ <= 0.0f) {
        ready_ = coming_ = false;  // (all gone, and the tracks with it)
        near_left_ = far_left_ = 0;
        return;
    }
    PROFILER_ZONE(g_profiler_ctx, "Snow on the ground");
    if (places_.empty()) {
        places_.assign((size_t)kSide * kSide, {0.0f, kNoLand, 1.0f, kNoLand});
        far_places_.assign((size_t)kFarSide * kFarSide, {0.0f, kNoLand, 1.0f, kNoLand});
    }
    if (corners_.empty()) {
        ready_ = false;
        return;
    }
    eye_ = eye;
    if (water_ != Water::Found()) {
        water_ = Water::Found();  // (where the brooks are is known now)
        if (ready_ || coming_) {
            only_ice_ = false;
            near_left_ = kSide;
            far_left_ = kFarSide;
        }
    }
    if (ice_ != Water::IceState()) {
        ice_ = Water::IceState();
        if (ready_ || coming_) {
            only_ice_ = !coming_ && (only_ice_ || (near_left_ <= 0 && far_left_ <= 0));
            near_left_ = kSide;
            far_left_ = kFarSide;
        }
    } else if (ready_ && near_left_ <= 0 && far_left_ <= 0 && Water::IceMoves()) {
        // (round and round as it grows or melts)
        only_ice_ = true;
        near_left_ = kSide;
        far_left_ = kFarSide;
    }
    if (!ready_ && !coming_ && deep_ < 0.1f) {
        // (the first of it: too thin to be seen for a while yet)
        coming_ = true;
        only_ice_ = false;
        x_ = Down(eye[0] / kPlace) - kSide / 2;
        z_ = Down(eye[2] / kPlace) - kSide / 2;
        far_x_ = Down(eye[0] / kFarPlace) - kFarSide / 2;
        far_z_ = Down(eye[2] / kFarPlace) - kFarSide / 2;
        crowns_of_ = over.Crowns();
        roof_shown_ = roof_state_;
        for (Place& p : places_) {
            p.pressed = 0.0f;
        }
        near_left_ = kSide;
        far_left_ = kFarSide;
    }
    Again(over);
    if (coming_) {
        Send(map_, places_, parts_, kSide, "Weather::Snow");
        Send(far_map_, far_places_, far_parts_, kFarSide, "Weather::SnowFar");
        if (near_left_ > 0 || far_left_ > 0) {
            return;
        }
        coming_ = false;
        settled_.assign(kSide, since_);
        ready_ = far_ready_ = true;
    }
    Follow(eye, over);
    FarFollow(eye, over);
    Settle(seconds);
    if (seconds > 0.0f) {
        Tread(scenegraph, eye);
    }
    Send(map_, places_, parts_, kSide, "Weather::Snow");
    Send(far_map_, far_places_, far_parts_, kFarSide, "Weather::SnowFar");
    Textures::Instance()->bindTexture(map_, TEX_SNOW);
    Textures::Instance()->PinUnit(TEX_SNOW, true);
    Textures::Instance()->bindTexture(far_map_, TEX_SNOW_FAR);
    Textures::Instance()->PinUnit(TEX_SNOW_FAR, true);
}

float SnowGround::Deep(const vec3& at) const {
    const int x = Down(at[0] / kPlace), z = Down(at[2] / kPlace);
    if (!Lies() || x < x_ || z < z_ || x >= x_ + kSide || z >= z_ + kSide) {
        return 0.0f;
    }
    const Place& p = At(x, z);
    return std::fabs(at[1] - p.land) < 0.8f ? deep_ * kDeepest * p.gets : 0.0f;
}

float SnowGround::Lying(float x, float z) const {
    const int px = Down(x / kPlace), pz = Down(z / kPlace);
    if (!Lies() || px < x_ || pz < z_ || px >= x_ + kSide || pz >= z_ + kSide) {
        return kNoLand;
    }
    const Place& p = At(px, pz);
    return deep_ * p.gets < 0.05f ? kNoLand : p.land + deep_ * kDeepest * p.gets;
}

float SnowGround::Much(float x, float z) const {
    const int cx = Down(x / kFarPlace), cz = Down(z / kFarPlace);
    if (!Lies() || !far_ready_ || cx < far_x_ || cz < far_z_ || cx >= far_x_ + kFarSide || cz >= far_z_ + kFarSide) {
        return 0.0f;
    }
    return deep_ * far_places_[(size_t)(cz & (kFarSide - 1)) * kFarSide + (cx & (kFarSide - 1))].gets;
}

vec4 SnowGround::Now() const {
    return vec4(deep_ * kDeepest, Smooth(0.0f, 0.35f, deep_), falls_, Weather::Now().look);
}

vec4 SnowGround::Map() const {
    const float half = kSide * 0.5f * kPlace;
    return vec4(x_ * kPlace + half, z_ * kPlace + half, 1.0f / (kSide * kPlace), ready_ ? half - 0.5f : 0.0f);
}

void SnowGround::DrawShell(int shader, bool distant) const {
    static VBOContainer corners, faces;
    static VertexLayout layout;
    static int count = 0;
    Graphics* graphics = Graphics::Instance();
    if (count == 0) {
        std::vector<GLfloat> c;
        std::vector<GLuint> f;
        for (int z = 0; z <= kShell; ++z) {
            for (int x = 0; x <= kShell; ++x) {
                c.insert(c.end(), {(GLfloat)x, 0.0f, (GLfloat)z});
            }
        }
        for (int z = 0; z < kShell; ++z) {
            for (int x = 0; x < kShell; ++x) {
                const GLuint a = z * (kShell + 1) + x, b = a + kShell + 1;
                for (GLuint i : {a, b, a + 1, a + 1, b, b + 1}) {
                    f.push_back(i);
                }
            }
        }
        corners.Fill(kVBOFloat | kVBOStatic, (GLuint)(c.size() * sizeof(GLfloat)), c.data());
        faces.Fill(kVBOElement | kVBOStatic, (GLuint)(f.size() * sizeof(GLuint)), f.data());
        count = (int)f.size();
        layout.Add("vertex_attrib", 0, 3);
    }
    Shaders* shaders = Shaders::Instance();
    const float step = distant ? kFarPlace : kShellStep, wide = kShell * step;
    shaders->SetUniformVec4("snow_shell", vec4((Down((eye_[0] - wide * 0.5f) / step) + 0.5f) * step, (Down((eye_[2] - wide * 0.5f) / step) + 0.5f) * step, step, wide * 0.5f));
    shaders->SetUniformVec4("snow_shape", vec4(eye_[0], eye_[2], deep_ * kDeepest, distant ? 1.0f / (kFarSide * kFarPlace) : 1.0f / (kSide * kPlace)));
    shaders->SetUniformVec4("snow_lake", Water::Shore(eye_));
    shaders->SetUniformFloat("snow_land", 1.0f / ((TerrainObject*)land_of_)->terrain_.Wide());
    Textures::Instance()->bindTexture(map_, TEX_SNOW);
    if (distant) {
        Textures::Instance()->bindTexture(far_map_, TEX_SNOW_FAR);
    }
    VBOContainer* vbos[1] = {&corners};
    graphics->BeginVertexLayout(layout, shader, vbos, faces.id());
    graphics->DrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT, 0);
    graphics->EndVertexLayout();
    graphics->ResetVertexAttribArrays();
}
