// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: ground that is uneven from the start (user 12-24): mounds, hollows and tussocks a step to a few across, as each kind of
// ground has them. Put on last, when all is planned and planted, and remembered apart (Land::rough): brooks, paths and drainage were laid on
// the land without them, and what stands on it is set down again (land_ground.cpp, settle). What is finer than this only the picture has
// (Source/Weather/rough.h).
#include "land.h"
#include "steady_math.h"

namespace land {
float Land::planned(float x, float z) const {
    if (rough.empty()) return height(x, z);
    const int i = min(510, max(-512, int(x + 512) - 512)), j = min(510, max(-512, int(z + 512) - 512));
    const float a = sat(x - i), b = sat(z - j);
    auto was = [&](int u, int v) { return cell(u, v).y - rough[at(u, v)]; };
    return mix(mix(was(i, j), was(i + 1, j), a), mix(was(i, j + 1), was(i + 1, j + 1), a), b);
}

void uneven(Land& l) {
    l.rough.assign(N * N, 0.f);
    // The soil stands higher about a trunk, on its roots: some to this side, some to that
    for (auto& o : l.objects) {
        if (o.kind != Tree || o.distant) continue;
        const float reach = std::clamp(1.1f + .085f * o.height, 1.5f, 3.4f), high = std::clamp(.012f * o.height, .06f, .24f);
        const int r = int(reach + 1.5f), cx = grid(o.foot.x), cz = grid(o.foot.z);
        const float turn = 9 * noise(o.foot.x, o.foot.z, 3, l.key + 220);
        for (int z = max(-H, cz - r); z <= min(H - 1, cz + r); ++z)
            for (int x = max(-H, cx - r); x <= min(H - 1, cx + r); ++x) {
                const float dx = x - o.foot.x, dz = z - o.foot.z, d = len(dx, dz), a = d > .3f ? steady::sin(3 * steady::atan2(dz, dx) + turn) : 0;
                float& at_ = l.rough[at(x, z)];
                at_ = max(at_, high * smooth(reach * (1 + .28f * a), .35f, d));
            }
    }
    for (int z = -H; z < H; ++z)
        for (int x = -H; x < H; ++x) {
            const int i = at(x, z);
            auto& c = l.cells[i];
            const float out = max(std::abs(float(x)), std::abs(float(z)));
            // (not by the water, nor in what somebody built, nor on what is steep or rock already; the hills round about are too far to see it)
            const float allow = smooth(1.5f, 6, c.bank) * smooth(1.4f, 4, c.brook) * (c.blocked || c.ledge ? .25f : 1) * (c.reserved && l.structures ? .2f : 1) *
                                smooth(1.0f, .55f, c.slope) * smooth(wall + 40, wall, out);
            if (allow <= 0) {
                l.rough[i] = 0;
                continue;
            }
            const float u = float(x), v = float(z), wood = sat(c.forest), sand = l.sandy(x, z), damp = sat(c.wet);
            const float broad = noise(u, v, 4.7f, l.key + 221), small = noise(u, v, 2.3f, l.key + 222), where = noise(u, v, 27, l.key + 223);
            // Wood: mounds and pits. Meadow: tussocks on a flatter ground, more of them where it is damp. Sand: long low swells
            const float floor = .085f * broad + .055f * small - .16f * smooth(.42f, .85f, broad * .7f + .5f * noise(u, v, 6.5f, l.key + 224));
            const float tuft = .045f * broad + (.05f + .07f * damp) * smooth(.12f, .75f, small + .35f * where) - .02f;
            const float swell = .05f * noise(u, v * .55f, 3.6f, l.key + 225) + .03f * broad;
            float bump = mix(mix(tuft, floor, wood), swell, sand) * (1.2f + .7f * sat(.5f + where));
            // The path is trodden down, its edges stand a little; and it keeps a third of the rest
            const float on = smooth(2.2f, .9f, c.trail);
            bump *= mix(1, .33f, on);
            // Where one fights the ground is nearly level
            const float field = smooth(4, 0, c.opening);
            bump = mix(bump, .22f * bump, field);
            const float worn = (.035f * smooth(1.9f, 2.6f, c.trail) * smooth(3.8f, 2.8f, c.trail) - .055f * smooth(1.6f, .5f, c.trail)) * (1 - field) * smooth(3, 8, c.bank) * smooth(3, 6, c.brook);
            l.rough[i] = allow * (l.rough[i] * (1 - on) * (1 - field) + bump) + allow * worn;
        }
    for (int i = 0; i < N * N; ++i) l.cells[i].y += l.rough[i];
}
}  // namespace land
