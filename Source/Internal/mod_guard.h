// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: mods made for the original game. A mod often brings whole copies of the original's scripts and shaders with its
// own changes in them; beside our newer files such a copy doesn't compile, or draws nothing. So:
//  - scripts come in sets: a script that a mod changes, itself or in anything it includes, is put together from the mod's files and the
//    original game's, never from ours; the fighters (enemies and players) go together. If that fails, ours alone
//  - menus are always ours; so are the shaders that we rewrote. A mod's other shaders get the original's includes
//  - a start or a level that didn't finish with mods on: the next start offers to leave them off
// A mod made for this game says so in its mod.xml (<OvergrowthOnline>true</OvergrowthOnline>): its files then go over ours as they are.
#pragma once

#include <Internal/modid.h>
#include <Internal/path.h>

#include <string>
#include <vector>

class ModInstance;

namespace ModGuard {

enum ScriptSet {
    kNormal,    // ours, and the mods made for this game
    kOriginal,  // every mod, and the original game's
    kMixed,     // every mod, and ours (a mod's script that the original's files don't fit)
    kPure       // ours alone
};

// The set a script (its path under Data/) is put together from, and a file of it
ScriptSet SetFor(const std::string& script);
Path FindScript(const std::string& script, ScriptSet set);

// A script with a mod's files in it didn't compile (or lacks functions the game calls): true if there is another set to try
bool ScriptFailed(const std::string& script, const std::string& why);
bool FromMod(const Path& path);  // (a file of a mod not made for this game)

// Shaders: is a mod's copy of this file left out; and a shader's include, by whose shader asks for it
bool SkipShader(const char* path, const ModID& mod);
bool FindShaderInclude(const char* path, const std::string& shader_file, char* buf, int buf_size);
bool FromMod(const std::string& file);

// What a mod does to the game, by its files
struct Effects {
    bool made_for_this = false;
    bool fighters = false;      // the fighters' scripts, or fighters of its own
    bool game_scripts = false;  // others of the game's scripts
    bool online_scripts = false;  // ... of them, one that ours does the online part in
    bool level_hooks = false;   // a script beside every level's
    int menus_left_out = 0;
    int shaders_left_out = 0;
};
Effects EffectsOf(const ModInstance& mod);
bool FitsOnline(const ModInstance& mod);       // (nothing but content: levels, characters, weapons, ...)
std::string Describe(const ModInstance& mod);  // for the player, "" if there is nothing to say
std::string NewsForMenu();                     // what the mods that are on change, once for each choice of mods ("" if told)
std::string ContentDigest(const ModInstance& mod);  // its files' names and sizes: is it the same mod on two machines

void ModsChanged();

// The guard over starts and level loads
bool OfferStartWithoutMods();  // (before the mods load)
bool StartsOff(const std::string& mod_id);  // (once for each mod, after "without mods")
void Loading();
void Frame();
void Finished();

}  // namespace ModGuard
