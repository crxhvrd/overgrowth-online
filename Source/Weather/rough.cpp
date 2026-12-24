// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
#include "rough.h"
#include "air.h"
#include "bodyparts.h"
#include "snow.h"

#include <Graphics/camera.h>
#include <Graphics/graphics.h>
#include <Graphics/shaders.h>
#include <Graphics/sky.h>
#include <Graphics/textures.h>
#include <Graphics/vbocontainer.h>
#include <Internal/config.h>
#include <Internal/profiler.h>
#include <Main/scenegraph.h>
#include <Math/vec3math.h>
#include <Objects/itemobject.h>
#include <Objects/movementobject.h>
#include <Objects/terrainobject.h>
#include <Threading/job_system.h>
#include <Water/water.h>

#include <algorithm>
#include <cmath>

namespace {

const float kNoLand = -10000.0f;
const float kReach = 21.0f;   // metres from the eye it is seen (fading from two thirds of that on: weather_rough.glsl)
const float kTracks = 14.0f;  // who treads is looked for this far off
const int kAcross = 480, kBlock = 60;  // the mesh: squares across, and of those in one part of it that is drawn or not

int Down(float x) { return (int)std::floor(x); }

float Smooth(float from, float to, float x) {
    x = std::max(0.0f, std::min(1.0f, (x - from) / (to - from)));
    return x * x * (3.0f - 2.0f * x);
}

float Corner(int x, int z, unsigned key) {
    unsigned h = key + (unsigned)x * 0x8DA6B343u + (unsigned)z * 0xD8163841u;
    h = (h ^ (h >> 16)) * 0x7FEB352Du;
    h = (h ^ (h >> 15)) * 0x846CA68Bu;
    return (h >> 8) * (2.0f / 16777216.0f) - 1.0f;
}

// -1 .. 1, smooth (turned against the world, each size another way: no rows)
float Noise(float x, float z, float size, unsigned key) {
    const float turn = 0.7f + 1.9f * key, c = std::cos(turn), s = std::sin(turn);
    const float u = (c * x + s * z) / size, v = (c * z - s * x) / size;
    const int i = Down(u), j = Down(v);
    const float a = Smooth(0.0f, 1.0f, u - i), b = Smooth(0.0f, 1.0f, v - j);
    const float n = Corner(i, j, key) * (1.0f - a) + Corner(i + 1, j, key) * a, f = Corner(i, j + 1, key) * (1.0f - a) + Corner(i + 1, j + 1, key) * a;
    return n * (1.0f - b) + f * b;
}

// What stands on turf, rock, the floor of a wood, earth and sand, metres (`share`: how much of the ground there is each)
float Relief(float x, float z, const float share[5]) {
    const float broad = Noise(x, z, 0.62f, 1), middle = Noise(x, z, 0.27f, 2), fine = Noise(x, z, 0.13f, 3), where = Noise(x, z, 2.3f, 4);
    float high = 0.0f;
    if (share[0] > 0.01f) {
        high += share[0] * (0.026f * Smooth(-0.35f, 0.75f, middle + 0.5f * broad) + 0.005f * (fine + 1.0f)) * (1.0f + 0.4f * where);
    }
    if (share[1] > 0.01f) {
        high += share[1] * (0.012f * std::fabs(middle) + 0.008f * std::fabs(broad));
    }
    if (share[2] > 0.01f) {
        // (roots come up here and there, long and winding)
        const float along = Noise(x, z, 1.15f, 5) + 0.22f * middle, root = std::max(0.0f, 1.0f - std::fabs(along) / 0.085f) * Smooth(0.05f, 0.45f, where);
        high += share[2] * (0.030f * Smooth(-0.6f, 0.9f, broad + 0.4f * middle) + 0.011f * (middle + 1.0f) + 0.005f * (fine + 1.0f) + 0.030f * root * root);
    }
    if (share[3] > 0.01f) {
        // (clods: round lumps with gaps between them, in some places; trodden smooth in others)
        const float clod = Smooth(-0.05f, 0.55f, Noise(x, z, 0.17f, 6)), rough = Smooth(-0.45f, 0.45f, where);
        high += share[3] * (0.022f * (0.5f + 0.5f * broad) + (0.010f + 0.022f * rough) * clod + 0.005f * rough * (fine + 1.0f));
    }
    if (share[4] > 0.01f) {
        // (soft hollows, as old steps and the wind leave them)
        const float soft = Noise(x, z, 0.78f, 7), old = Smooth(0.10f, 0.62f, Noise(x, z, 0.36f, 8) + 0.25f * where);
        high += share[4] * (0.058f * Smooth(-0.6f, 0.6f, soft) + 0.034f * (1.0f - old) + 0.004f * (middle + 1.0f));
    }
    return high;
}

float Clamp(float x) { return std::max(0.0f, std::min(1.0f, x)); }

}  // namespace

void RoughGround::Clear() {
    if (map_.valid()) {
        Textures::Instance()->PinUnit(TEX_ROUGH, false);
    }
    *this = RoughGround();
}

void RoughGround::Know(const SnowGround& ground, int x, int z) {
    const Terrain& terrain = land_of_->terrain_;
    float land[kTile * kTile];
    ground.LandOf(x * kTile, z * kTile, kTile, kPlace, land);
    const float wide = terrain.Wide();
    for (int b = 0; b < kTile; ++b) {
        for (int a = 0; a < kTile; ++a) {
            Place& p = At(x * kTile + a, z * kTile + b);
            p = {land[b * kTile + a], 0.0f, 0.0f};
            const float wx = (x * kTile + a + 0.5f) * kPlace, wz = (z * kTile + b + 0.5f) * kPlace, u = wx / wide + 0.5f, v = wz / wide + 0.5f;
            if (p.land <= kNoLand || u <= 0.001f || v <= 0.001f || u >= 0.999f || v >= 0.999f) {
                continue;
            }
            // (not under water nor at its edge: where that is goes by the land)
            const float water = Water::Still(wx, wz), over = water > kNoLand ? p.land - water : 9.0f;
            if (over < 0.02f) {
                continue;
            }
            const vec3 w = Terrain::MapColor(terrain.weight_bitmap, u, v).xyz();
            const float last = Clamp(1.0f - w[0] - w[1] - w[2]), red = Terrain::MapColor(terrain.color_bitmap, u, v)[0], pale = Clamp((std::pow(red, 2.2f) - 0.16f) / 0.10f);
            const float share[5] = {w[0], w[1], w[2], last * (1.0f - pale), last * pale};
            const int n = kTile - 1;
            const float dx = (land[b * kTile + std::min(n, a + 1)] - land[b * kTile + std::max(0, a - 1)]) / ((std::min(n, a + 1) - std::max(0, a - 1)) * kPlace);
            const float dz = (land[std::min(n, b + 1) * kTile + a] - land[std::max(0, b - 1) * kTile + a]) / ((std::min(n, b + 1) - std::max(0, b - 1)) * kPlace);
            p.high = Relief(wx, wz, share) * Smooth(0.02f, 0.25f, over) * Smooth(1.6f, 0.7f, std::sqrt(dx * dx + dz * dz));
        }
    }
}

// Something round from `a` to `b`, its underside at `low`, treads it flat
void RoughGround::Press(const vec3& a, const vec3& b, float round, float low, float much) {
    const float reach = round + 0.10f;
    const int x0 = std::max(x_ * kTile, Down((std::min(a[0], b[0]) - reach) / kPlace)), x1 = std::min((x_ + kTiles) * kTile - 1, Down((std::max(a[0], b[0]) + reach) / kPlace));
    const int z0 = std::max(z_ * kTile, Down((std::min(a[2], b[2]) - reach) / kPlace)), z1 = std::min((z_ + kTiles) * kTile - 1, Down((std::max(a[2], b[2]) + reach) / kPlace));
    const float ux = b[0] - a[0], uz = b[2] - a[2], long2 = std::max(1e-6f, ux * ux + uz * uz);
    for (int z = z0; z <= z1; ++z) {
        for (int x = x0; x <= x1; ++x) {
            Place& p = At(x, z);
            if (p.high <= 0.0f || low > p.land + p.high + 0.02f || low < p.land - 0.6f) {
                continue;
            }
            const float px = (x + 0.5f) * kPlace - a[0], pz = (z + 0.5f) * kPlace - a[2], t = Clamp((px * ux + pz * uz) / long2);
            const float off = std::sqrt((px - ux * t) * (px - ux * t) + (pz - uz * t) * (pz - uz * t)), flat = much * Smooth(reach, round + 0.02f, off);
            if (flat > p.flat + 0.02f) {
                p.flat = flat;
                for (int k = 0; k < 9; ++k) {  // (its neighbours' slopes too)
                    TileAt(Down((x + k % 3 - 1) / (float)kTile), Down((z + k / 3 - 1) / (float)kTile)).changed = true;
                }
            }
        }
    }
}

void RoughGround::Tread(SceneGraph* scenegraph, const vec3& eye) {
    for (Object* o : scenegraph->movement_objects_) {
        MovementObject* mo = (MovementObject*)o;
        if (distance_squared(mo->position, eye) > kTracks * kTracks || !mo->visible || mo->rigged_object() == NULL) {
            continue;
        }
        Weather::EachBodyPart(mo, [&](const vec3& a, const vec3& b, float wide, float thick, const vec3&) { Press(a, b, wide, std::min(a[1], b[1]) - thick, 1.0f); });
    }
    // (a sword is thinner than a clod is high: where one lies there are none)
    for (Object* o : scenegraph->item_objects_) {
        ItemObject* io = (ItemObject*)o;
        const BulletObject* body = io->FreeBody();
        if (body == NULL || body->body == NULL || !body->shape || distance_squared(io->GetPhysicsPosition(), eye) > kTracks * kTracks) {
            continue;
        }
        btTransform still;
        still.setIdentity();
        btVector3 lo, hi;
        body->shape->getAabb(still, lo, hi);
        const btVector3 half = (hi - lo) * 0.5f, mid = (hi + lo) * 0.5f;
        const int l = half.maxAxis();
        if (half[l] > 1.5f) {
            continue;
        }
        const mat4 turn = body->GetRotation();
        vec3 along(0.0f);
        along[l] = (float)half[l];
        along = turn * along;
        const vec3 at = body->GetPosition() + turn * vec3((float)mid[0], (float)mid[1], (float)mid[2]);
        const float wide = std::max(half[(l + 1) % 3], half[(l + 2) % 3]), thick = std::min(half[(l + 1) % 3], half[(l + 2) % 3]);
        Press(at - along, at + along, std::min(0.3f, wide), at[1] - std::fabs(along[1]) - thick, 1.0f);
    }
}

void RoughGround::Send() {
    Textures* textures = Textures::Instance();
    if (!map_.valid()) {
        map_ = textures->makeRectangularTexture(kSide, kSide, GL_RGBA32F, GL_RGBA);
        for (GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) {
            textures->SetSamplingParameter(map_, wrap, GL_REPEAT);
        }
        textures->SetSamplingParameter(map_, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        textures->SetSamplingParameter(map_, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        textures->SetTextureName(map_, "Weather::Rough");
    }
    static std::vector<int> which;
    static std::vector<float> data;
    which.clear();
    for (int i = 0; i < kTiles * kTiles; ++i) {
        if (tiles_[i].changed) {
            tiles_[i].changed = false;
            which.push_back(i);
        }
    }
    const size_t each = (size_t)kTile * kTile * 4;
    data.resize(which.size() * each);
    Jobs::ParallelFor((int)which.size(), 8, [&](int begin, int end) {
        for (int n = begin; n < end; ++n) {
            const int tx = which[n] % kTiles * kTile, tz = which[n] / kTiles * kTile;
            const auto high = [&](int x, int z) { const Place& p = At(x, z); return p.high * (1.0f - p.flat); };
            for (int b = 0; b < kTile; ++b) {
                for (int a = 0; a < kTile; ++a) {
                    float* to = &data[n * each + ((size_t)b * kTile + a) * 4];
                    const int x = tx + a, z = tz + b;
                    to[0] = At(x, z).land;
                    to[1] = high(x, z);
                    to[2] = (high(x + 1, z) - high(x - 1, z)) / (2.0f * kPlace);
                    to[3] = (high(x, z + 1) - high(x, z - 1)) / (2.0f * kPlace);
                }
            }
        }
    });
    for (size_t n = 0; n < which.size(); ++n) {
        textures->UpdatePart(map_, which[n] % kTiles * kTile, which[n] / kTiles * kTile, kTile, kTile, &data[n * each]);
    }
}

void RoughGround::Update(SceneGraph* scenegraph, const SnowGround& ground, const vec3& eye, float seconds) {
    const TerrainObject* land = scenegraph->terrain_object_;
    const bool wanted = !config.HasKey("rough_ground") || config["rough_ground"].toNumber<bool>();
    if (land != land_of_ || !wanted) {
        if (land_of_ != nullptr) {
            Clear();
        }
        if (!wanted) {
            return;
        }
        land_of_ = land;
        any_ = land != nullptr && !land->terrain_info().minimal && Sky::Natural() && land->terrain_.weight_bitmap.valid() && land->terrain_.color_bitmap.valid();
    }
    // (under a hand's breadth of snow none of it is seen)
    if (!any_ || !ground.HasLand() || Weather::Now().deep > 0.6f) {
        ready_ = false;
        return;
    }
    PROFILER_ZONE(g_profiler_ctx, "Rough ground");
    eye_ = eye;
    const float wide = kTile * kPlace;
    const int x = Down(eye[0] / wide + 0.5f) - kTiles / 2, z = Down(eye[2] / wide + 0.5f) - kTiles / 2;
    if (places_.empty()) {
        places_.assign((size_t)kSide * kSide, {kNoLand, 0.0f, 0.0f});
        tiles_.assign((size_t)kTiles * kTiles, Tile());
        x_ = x;
        z_ = z;
    }
    if (x != x_ || z != z_) {
        for (int b = z; b < z + kTiles; ++b) {
            for (int a = x; a < x + kTiles; ++a) {
                if (a < x_ || b < z_ || a >= x_ + kTiles || b >= z_ + kTiles) {
                    TileAt(a, b).known = false;
                }
            }
        }
        x_ = x;
        z_ = z;
    }
    static std::vector<int> fresh;
    fresh.clear();
    for (int k = 0; k < kTiles * kTiles; ++k) {
        if (!TileAt(x_ + k % kTiles, z_ + k / kTiles).known) {
            fresh.push_back(k);
        }
    }
    Jobs::ParallelFor((int)fresh.size(), 4, [&](int begin, int end) {
        for (int n = begin; n < end; ++n) {
            Know(ground, x_ + fresh[n] % kTiles, z_ + fresh[n] / kTiles);
        }
    });
    for (int k : fresh) {
        TileAt(x_ + k % kTiles, z_ + k / kTiles).known = true;
        for (int n = 0; n < 9; ++n) {
            TileAt(x_ + k % kTiles + n % 3 - 1, z_ + k / kTiles + n / 3 - 1).changed = true;
        }
    }
    if (seconds > 0.0f) {
        Tread(scenegraph, eye);
    }
    Send();
    ready_ = true;
    Textures::Instance()->bindTexture(map_, TEX_ROUGH);
    Textures::Instance()->PinUnit(TEX_ROUGH, true);
}

vec4 RoughGround::Map() const {
    return ready_ ? vec4(Smooth(0.6f, 0.1f, Weather::Now().deep), 0.0f, 1.0f / (kSide * kPlace), kReach) : vec4(0.0f);  // (snow fills it up)
}

void RoughGround::DrawShell(const Camera* camera, bool distant) const {
    static VBOContainer corners, faces;
    static VertexLayout layout;
    static const int kBlocks = kAcross / kBlock, kEach = kBlock * kBlock * 6;
    if (layout.Count() == 0) {
        std::vector<GLfloat> c;
        std::vector<GLuint> f;
        for (int z = 0; z <= kAcross; ++z) {
            for (int x = 0; x <= kAcross; ++x) {
                c.insert(c.end(), {(GLfloat)x, 0.0f, (GLfloat)z});
            }
        }
        for (int n = 0; n < kBlocks * kBlocks; ++n) {
            for (int k = 0; k < kBlock * kBlock; ++k) {
                const GLuint a = (n / kBlocks * kBlock + k / kBlock) * (kAcross + 1) + n % kBlocks * kBlock + k % kBlock, b = a + kAcross + 1;
                for (GLuint i : {a, b, a + 1, a + 1, b, b + 1}) {
                    f.push_back(i);
                }
            }
        }
        corners.Fill(kVBOFloat | kVBOStatic, (GLuint)(c.size() * sizeof(GLfloat)), c.data());
        faces.Fill(kVBOElement | kVBOStatic, (GLuint)(f.size() * sizeof(GLuint)), f.data());
        layout.Add("vertex_attrib", 0, 3);
    }
    Shaders* shaders = Shaders::Instance();
    Graphics* graphics = Graphics::Instance();
    const float step = distant ? 0.1f : 0.05f, half = kAcross * step * 0.5f;
    const float from_x = Down((eye_[0] - half) / step) * step, from_z = Down((eye_[2] - half) / step) * step;
    shaders->SetUniformVec4("rough_shell", vec4(from_x, from_z, step, distant ? 1.0f : 0.0f));
    shaders->SetUniformVec4("rough_at", Map());
    shaders->SetUniformFloat("rough_land", 1.0f / land_of_->terrain_.Wide());
    Textures::Instance()->bindTexture(map_, TEX_ROUGH);
    VBOContainer* vbos[1] = {&corners};
    graphics->BeginVertexLayout(layout, shaders->bound_program, vbos, faces.id());
    // (what is not seen is left out, neighbours that are go in one draw)
    int first = -1;
    for (int n = 0; n <= kBlocks * kBlocks; ++n) {
        bool seen = false;
        if (n < kBlocks * kBlocks) {
            const float x = from_x + n % kBlocks * kBlock * step, z = from_z + n / kBlocks * kBlock * step, wide = kBlock * step;
            // (its nearest corner past where it is seen; or all of it inside the finer mesh)
            const float nx = std::max(0.0f, std::max(x - eye_[0], eye_[0] - x - wide)), nz = std::max(0.0f, std::max(z - eye_[2], eye_[2] - z - wide));
            const float fx = std::max(std::fabs(x - eye_[0]), std::fabs(x + wide - eye_[0])), fz = std::max(std::fabs(z - eye_[2]), std::fabs(z + wide - eye_[2]));
            seen = nx * nx + nz * nz < kReach * kReach && !(distant && fx * fx + fz * fz < 11.0f * 11.0f);
            if (seen) {
                float lo = 1e9f, hi = -1e9f;
                for (int k = 0; k < 25; ++k) {
                    const float land = At(Down((x + wide * 0.25f * (k % 5)) / kPlace), Down((z + wide * 0.25f * (k / 5)) / kPlace)).land;
                    if (land > kNoLand) {
                        lo = std::min(lo, land);
                        hi = std::max(hi, land);
                    }
                }
                seen = lo <= hi && camera->checkBoxInFrustum(vec3(x, lo - 1.0f, z), vec3(x + wide, hi + 1.0f, z + wide));
            }
        }
        if (seen && first < 0) {
            first = n;
        } else if (!seen && first >= 0) {
            graphics->DrawElements(GL_TRIANGLES, (n - first) * kEach, GL_UNSIGNED_INT, (const void*)((size_t)first * kEach * sizeof(GLuint)));
            first = -1;
        }
    }
    graphics->EndVertexLayout();
    graphics->ResetVertexAttribArrays();
}
