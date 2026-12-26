// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: far trees as one card each (docs_impostor_plan.md). A tree is painted from 128 sides, in rings about it, most of them from
// where one looks at a tree; envobject.vert and .frag (#CARD) turn the card to the eye and take the pictures nearest to that view. Each has the
// colour and how much of it is there, and which way it faces, how deep it lies and whether it is wood. Made on the player's PC with the trees.
#pragma once
#include <string>
#include <vector>

namespace mapgen {

struct CardCorner { float p[3], n[3], u, v; };
struct CardTri { CardCorner c[3]; int part; };
struct CardPart {
    std::string color, through;  // the game's pictures, "Data/Textures/...tga"; through: of the light a leaf lets by, "" for wood
    float tint[3];               // wood: its own; the leaves have their object's
    bool wood;
};
struct Card {
    float centre[3], radius;  // where it stands among the triangles; all of the tree is within this
    float through[3];         // the light its leaves let by, to their own colour
    int at;                   // metres: from where on a texel of its pictures is no larger than a pixel
};
// Writes <base>.obj and its pictures (what the game packs them in keeps one channel and the alpha apart, no more): <base>_c.tga colour, how much
// is there; <base>_n.tga which way it faces (g, a); <base>_d.tga wood (g), its depth (a)
bool bake_card(const std::string& game, const std::string& base, const std::vector<CardTri>& tris, const std::vector<CardPart>& parts, Card* card);

}  // namespace mapgen
