// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
#include "far_meadow.h"

#include <Graphics/graphics.h>
#include <Graphics/shaders.h>
#include <Graphics/textures.h>
#include <Internal/config.h>

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

namespace {

const int kSide = 1024;
const float kWide = 40.0f, kTall = 0.50f;  // metres
const float kPlace = kWide / kSide;

int Wrap(int a) { return a & (kSide - 1); }

float Byte(float x) { return std::max(0.0f, std::min(255.0f, x * 255.0f + 0.5f)); }

// Thousands of tufts, each a dome of blades leaning outward, the higher one seen wherever two meet
void Grow(std::vector<unsigned char>& out) {
    std::vector<float> high(kSide * kSide, 0.0f), tone(kSide * kSide, 0.5f);
    std::minstd_rand rng(20261225u);
    std::uniform_real_distribution<float> any(0.0f, 1.0f);
    auto tufts = [&](float apart, float least, float most, float low, float top, float share) {
        const int across = (int)(kWide / apart);
        for (int cell = 0; cell < across * across; ++cell) {
            const float x = (cell % across + any(rng)) * kWide / across, z = (cell / across + any(rng)) * kWide / across;
            const float round = least + (most - least) * any(rng), tall = low + (top - low) * any(rng), own = any(rng), turn = any(rng) * 6.2832f, blades = 9.0f + 8.0f * any(rng);
            if (any(rng) > share) continue;
            const int reach = (int)(round * 1.25f / kPlace) + 1, cx = (int)(x / kPlace), cz = (int)(z / kPlace);
            for (int b = -reach; b <= reach; ++b) {
                for (int a = -reach; a <= reach; ++a) {
                    const float dx = (cx + a + 0.5f) * kPlace - x, dz = (cz + b + 0.5f) * kPlace - z;
                    const float r = std::sqrt(dx * dx + dz * dz) / round, way = std::atan2(dz, dx);
                    const float blade = 0.5f + 0.5f * std::cos(way * std::floor(blades) + turn + 2.0f * r);
                    const float edge = 0.72f + 0.45f * blade;
                    if (r >= edge) continue;
                    const float h = tall * std::pow(1.0f - r / edge, 0.55f) * (0.78f + 0.22f * blade);
                    const size_t at = (size_t)Wrap(cz + b) * kSide + Wrap(cx + a);
                    if (h > high[at]) {
                        high[at] = h;
                        tone[at] = own;
                    }
                }
            }
        }
    };
    tufts(0.24f, 0.12f, 0.24f, 0.22f, 0.55f, 1.0f);
    tufts(0.42f, 0.18f, 0.36f, 0.38f, 0.78f, 0.75f);
    tufts(1.10f, 0.30f, 0.62f, 0.62f, 1.00f, 0.42f);

    // (how much of the sky a place between them sees: how high it is against the mean about it)
    std::vector<double> sums((kSide + 1) * (kSide + 1), 0.0);
    for (int z = 0; z < kSide; ++z) {
        for (int x = 0; x < kSide; ++x) {
            sums[(z + 1) * (kSide + 1) + x + 1] = high[z * kSide + x] + sums[z * (kSide + 1) + x + 1] + sums[(z + 1) * (kSide + 1) + x] - sums[z * (kSide + 1) + x];
        }
    }
    const int about = (int)(0.30f / kPlace);
    out.resize(kSide * kSide * 4);
    for (int z = 0; z < kSide; ++z) {
        for (int x = 0; x < kSide; ++x) {
            const int x0 = std::max(0, x - about), x1 = std::min(kSide, x + about + 1), z0 = std::max(0, z - about), z1 = std::min(kSide, z + about + 1);
            const double sum = sums[z1 * (kSide + 1) + x1] - sums[z0 * (kSide + 1) + x1] - sums[z1 * (kSide + 1) + x0] + sums[z0 * (kSide + 1) + x0];
            const float mean = (float)(sum / ((x1 - x0) * (z1 - z0)));
            const size_t at = (size_t)z * kSide + x;
            unsigned char* p = &out[at * 4];
            p[0] = (unsigned char)Byte(high[at]);
            p[1] = (unsigned char)Byte(tone[at]);
            p[2] = (unsigned char)Byte(0.72f + 1.1f * (high[at] - mean));
            p[3] = 255;
        }
    }
}

}  // namespace

void FarMeadow::Set(float near_dist, float far_dist) {
    Textures* textures = Textures::Instance();
    static TextureRef picture;
    if (!picture.valid()) {
        std::vector<unsigned char> data;
        Grow(data);
        picture = textures->makeTexture(kSide, kSide, GL_RGBA8, GL_RGBA, true, data.data());
        for (GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) {
            textures->SetSamplingParameter(picture, wrap, GL_REPEAT);
        }
        textures->SetSamplingParameter(picture, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        textures->SetSamplingParameter(picture, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        textures->SetTextureName(picture, "FarMeadow");
        textures->GenerateMipmap(picture);
    }
    textures->bindTexture(picture, TEX_FAR_MEADOW);
    const bool on = !config.HasKey("far_meadow") || config["far_meadow"].toNumber<bool>();
    // (it comes in as the tufts begin to thin, so the land between them is turf already when the last are gone)
    Shaders::Instance()->SetUniformVec4("far_meadow", on ? vec4(1.0f / kWide, kTall, near_dist * 0.55f, near_dist + 0.35f * (far_dist - near_dist)) : vec4(0.0f, 0.0f, 1e6f, 2e6f));
}
