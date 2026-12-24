// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the screen between the start of the game and its first menu or level, while the shaders are made
// (Engine::MakeShaders): one of the menu's own pictures, which the menu then goes on with, the game's name, and how far it is.
#pragma once

#include <Asset/Asset/texture.h>

#include <string>

class AssetManager;

class StartupScreen {
   public:
    explicit StartupScreen(AssetManager* assets);
    // done: 0 .. 1; seconds: since it came up
    void Draw(float done, float seconds);
    // The picture, as the menu's scripts name it ("" if there is none)
    const std::string& Picture() const { return picture_name_; }

   private:
    std::string picture_name_;
    TextureAssetRef picture_, name_, white_;
    float shown_ = 0.0f, last_ = 0.0f;
};
