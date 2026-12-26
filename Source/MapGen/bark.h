// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: bark from scans on the trees' wood (Tools/materials/make_bark.py makes the pictures). The game's trunks and logs are laid
// out with their grain along v, each limb a piece of its own; here the pieces get the size the bark has in the world and are moved so
// that it goes on from one to the next.
#pragma once
#include <string>
#include <vector>

namespace mapgen {

struct BarkCorner { double x, y, z, u, v; };
struct Bark { const char* name; double wide, tall; };  // the picture, and the metres it shows

// By the picture the wood had; null: it keeps it
const Bark* bark_for(const std::string& color_map);
// Three corners a triangle. `scale`: how large the object mostly stands on the maps
void lay_bark(std::vector<BarkCorner>* corners, const Bark& bark, double scale);
// The object's file for it
std::string bark_xml(const std::string& model, const Bark& bark);

}  // namespace mapgen
