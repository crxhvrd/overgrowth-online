// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// (see mod_guard.h)
#include "mod_guard.h"

#include <Internal/config.h>
#include <Internal/filesystem.h>
#include <Internal/modloading.h>
#include <Compat/fileio.h>
#include <Logging/logdata.h>

#include <SDL.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include <set>
#include <sstream>

extern std::string script_dir_path;  // "Data/Scripts/"

namespace ModGuard {
namespace {

const char* const kFighters[] = {"enemycontrol.as", "playercontrol.as"};

// Menus, and what they are made of. (Files that only we have are ours too, see IsOurs)
const char* const kMenus[] = {"mainmenu.as", "mainmenu_micah_new.as", "menu_common.as", "play_menu.as", "main_menu_settings.as", "settings.as",
                              "credits.as", "custom_levels.as", "difficulty_menu.as", "arena_campaign_menu.as", "standard_campaign_menu.as",
                              "therium_campaign_menu.as", "theriumcredits.as", "theriumcreditsss.as", "theriumplay_menu.as", "modmenu/main.as",
                              "multiplayer_menu.as", "multiplayer_menu_connecting.as"};

const char* const kStages[] = {".vert", ".frag", ".geom", ".tess_eval", ".tess_ctrl", ".comp"};

std::recursive_mutex g_lock;  // (shaders are read on several threads)
std::map<std::string, int> g_sets;            // script -> its set
std::map<std::string, int> g_failed;          // script -> the set to use since another failed
std::map<std::string, bool> g_shaders;        // a shader's name -> ours stays
std::map<std::string, Effects> g_effects;     // a mod's folder -> what it does
std::map<std::string, std::string> g_digests;  // a mod's folder -> ContentDigest
std::map<std::string, std::string> g_failures;  // a mod's name -> the first script of it that failed

std::string Clean(const std::string& path) {
    std::string out;
    for (char c : path) {
        c = c == '\\' ? '/' : c;
        if (c != '/' || out.empty() || out.back() != '/') {
            out += c;
        }
    }
    return out;
}

std::string Lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return (char)tolower(c); });
    return text;
}

bool StartsWith(const std::string& text, const std::string& start) {
    return text.compare(0, start.size(), start) == 0;
}

bool ForThisGame(const ModID& id) {
    if (id == CoreGameModID) {
        return true;
    }
    ModInstance* mod = ModLoading::Instance().GetMod(id);
    return mod == nullptr || mod->IsCore() || mod->MadeForThis();
}

bool AnyOtherMods() {
    for (int i = 0; i < mod_paths.num_paths; ++i) {
        if (!ForThisGame(mod_paths.mod_path_ids[i])) {
            return true;
        }
    }
    return false;
}

bool At(const char* folder, const std::string& path, std::string* full) {
    char buf[kPathSize];
    AssemblePath(folder, path.c_str(), buf, kPathSize);
    *full = buf;
    return CheckFileAccess(buf);
}

// Ours is the first of the game's folders with a file, the original's the last
int DataFolder(const std::string& path, bool original) {
    std::string full;
    for (int n = 0; n < vanilla_data_paths.num_paths; ++n) {
        const int i = original ? vanilla_data_paths.num_paths - 1 - n : n;
        if (At(vanilla_data_paths.paths[i], path, &full)) {
            return i;
        }
    }
    return -1;
}

bool HaveOriginal() {
    const std::string known = script_dir_path + "aschar.as";
    const int ours = DataFolder(known, false);
    return ours != -1 && ours != DataFolder(known, true);
}

bool IsOurs(const std::string& script) {
    if (StartsWith(script, script_dir_path)) {
        const std::string name = Lower(script.substr(script_dir_path.size()));
        for (const char* menu : kMenus) {
            if (name == menu) {
                return true;
            }
        }
    }
    const int ours = DataFolder(script, false);
    return ours != -1 && HaveOriginal() && ours == DataFolder(script, true) && ours == DataFolder(script_dir_path + "aschar.as", false);
}

std::string ReadText(const std::string& file) {
    std::string text;
    if (FILE* f = my_fopen(file.c_str(), "rb")) {
        char buf[16384];
        size_t size;
        while ((size = fread(buf, 1, sizeof(buf), f)) > 0) {
            text.append(buf, size);
        }
        fclose(f);
    }
    return text;
}

std::string Unspaced(std::string text) {
    text.erase(std::remove_if(text.begin(), text.end(), [](unsigned char c) { return isspace(c) != 0; }), text.end());
    return text;
}

// (as ScriptFile::ExpandIncludePaths reads them: one behind a comment doesn't count)
std::vector<std::string> IncludesOf(const std::string& text) {
    std::vector<std::string> includes;
    for (size_t at = text.find("#include"); at != std::string::npos; at = text.find("#include", at + 8)) {
        const size_t line = text.find_last_of("\r\n", at);
        const size_t begin = line == std::string::npos ? 0 : line + 1;
        if (text.find_first_not_of(" \t", begin) != at) {
            continue;
        }
        const size_t open = text.find('"', at);
        const size_t close = open == std::string::npos ? open : text.find('"', open + 1);
        if (close != std::string::npos && text.find_first_of("\r\n", at) > close) {
            includes.push_back(text.substr(open + 1, close - open - 1));
        }
    }
    return includes;
}

typedef Path (*Finder)(const std::string& script, const ModInstance* mod);

Path InOriginalSet(const std::string& script, const ModInstance*) {
    return FindScript(script, kOriginal);
}

Path InNormalSet(const std::string& script, const ModInstance*) {
    return FindScript(script, kNormal);
}

Path InMixedSet(const std::string& script, const ModInstance*) {
    return FindScript(script, kMixed);
}

// (a mod that may be off: its folder, then the original's)
Path InMod(const std::string& script, const ModInstance* mod) {
    Path path;
    std::string full;
    if (At(mod->path.c_str(), script, &full)) {
        FormatString(path.resolved, kPathSize, "%s", full.c_str());
        FormatString(path.original, kPathSize, "%s", script.c_str());
        path.valid = true;
        path.mod_source = mod->GetSid();
        return path;
    }
    const int folder = DataFolder(script, true);
    if (folder != -1) {
        At(vanilla_data_paths.paths[folder], script, &full);
        FormatString(path.resolved, kPathSize, "%s", full.c_str());
        FormatString(path.original, kPathSize, "%s", script.c_str());
        path.valid = true;
        path.mod_source = CoreGameModID;
    }
    return path;
}

// Every file a script is made of, itself first
std::map<std::string, Path> FilesOf(const std::string& script, Finder find, const ModInstance* mod = nullptr) {
    std::map<std::string, Path> files;
    std::vector<std::string> todo(1, script);
    while (!todo.empty()) {
        const std::string next = todo.back();
        todo.pop_back();
        if (files.count(next) != 0) {
            continue;
        }
        const Path path = find(next, mod);
        files[next] = path;
        if (path.isValid()) {
            for (const std::string& include : IncludesOf(ReadText(path.GetFullPathStr()))) {
                todo.push_back(Clean(script_dir_path + include));
            }
        }
    }
    return files;
}

// (mods often carry the original's files along unchanged: such a copy changes nothing)
bool SameAsOriginal(const std::string& script, const std::string& file) {
    const int folder = DataFolder(script, true);
    std::string original;
    return folder != -1 && At(vanilla_data_paths.paths[folder], script, &original) && Unspaced(ReadText(file)) == Unspaced(ReadText(original));
}

bool Touched(const std::string& script) {
    for (const auto& file : FilesOf(script, &InOriginalSet)) {
        if (file.second.isValid() && !ForThisGame(file.second.GetModsource()) && !IsOurs(file.first) &&
            !SameAsOriginal(file.first, file.second.GetFullPathStr())) {
            return true;
        }
    }
    return false;
}

bool IsFighter(const std::string& script) {
    for (const char* fighter : kFighters) {
        if (script == script_dir_path + fighter) {
            return true;
        }
    }
    return false;
}

// A shader's text without comments and spaces (ours carry Wolfire's licence text, the original's don't)
std::string Bare(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '/' && i + 1 < text.size() && text[i + 1] == '/') {
            i = std::min(text.find('\n', i), text.size());
        } else if (text[i] == '/' && i + 1 < text.size() && text[i + 1] == '*') {
            i = std::min(text.find("*/", i + 2), text.size());
            i += i < text.size() ? 1 : 0;
        } else if (!isspace((unsigned char)text[i])) {
            out += text[i];
        }
    }
    return out;
}

bool WeRewrote(const std::string& shader) {
    const int ours = DataFolder(shader, false);
    const int original = DataFolder(shader, true);
    if (ours == -1) {
        return false;
    }
    if (ours == original) {  // (only one of the two has it: ours, unless the original's folder is where it is)
        return !HaveOriginal() || ours == DataFolder(script_dir_path + "aschar.as", false);
    }
    std::string a, b;
    At(vanilla_data_paths.paths[ours], shader, &a);
    At(vanilla_data_paths.paths[original], shader, &b);
    return Bare(ReadText(a)) != Bare(ReadText(b));
}

// A shader's stages belong together: one of them rewritten, all of them ours
bool ShaderStaysOurs(const std::string& path) {
    const size_t dot = path.rfind('.');
    if (dot == std::string::npos) {
        return false;
    }
    if (path.compare(dot, std::string::npos, ".glsl") == 0) {
        return true;  // (included by our shaders; a mod's own ask FindShaderInclude)
    }
    const std::string name = path.substr(0, dot);
    std::lock_guard<std::recursive_mutex> hold(g_lock);
    auto known = g_shaders.find(name);
    if (known != g_shaders.end()) {
        return known->second;
    }
    bool ours = false;
    for (const char* stage : kStages) {
        ours = ours || WeRewrote(name + stage);
    }
    g_shaders[name] = ours;
    return ours;
}

// A mod's files under one of its folders, as paths under Data/
std::vector<std::string> FilesUnder(const ModInstance& mod, const std::string& folder, bool sizes = false) {
    std::vector<std::string> files;
    std::error_code error;
    const std::filesystem::path root = std::filesystem::u8path(mod.path);
    const std::filesystem::path start = folder.empty() ? root : root / std::filesystem::u8path(folder);
    std::filesystem::recursive_directory_iterator it(start, std::filesystem::directory_options::skip_permission_denied, error);
    for (; !error && it != std::filesystem::recursive_directory_iterator(); it.increment(error)) {
        std::error_code ignored;
        if (!it->is_regular_file(ignored)) {
            continue;
        }
        std::string name = Clean(std::filesystem::path(it->path()).lexically_relative(root).generic_u8string());
        if (sizes) {
            const uintmax_t size = it->file_size(ignored);
            name = Lower(name) + ":" + std::to_string(ignored ? 0 : size);
        }
        files.push_back(name);
    }
    std::sort(files.begin(), files.end());
    return files;
}

std::string GuardFile() {
    return GetWritePath(CoreGameModID) + "mods_loading.txt";
}

int g_frames = -1;               // since a load with mods began (-1: none)
bool g_without_mods = false;     // chosen at this start
std::set<std::string> g_put_off;  // the mods it was done for

std::string NamesOfActive() {
    std::string names;
    for (ModInstance* mod : ModLoading::Instance().GetAllMods()) {
        if (mod->IsActive() && !mod->IsCore()) {
            names += (names.empty() ? "" : ", ") + mod->name.str();
        }
    }
    return names;
}

}  // namespace

Path FindScript(const std::string& script, ScriptSet set) {
    Path path;
    FormatString(path.original, kPathSize, "%s", script.c_str());
    path.valid = false;
    std::string full;
    if (set != kPure) {
        for (int i = 0; i < mod_paths.num_paths; ++i) {
            const ModID& id = mod_paths.mod_path_ids[i];
            if ((set == kNormal && !ForThisGame(id)) || !At(mod_paths.paths[i], script, &full)) {
                continue;
            }
            FormatString(path.resolved, kPathSize, "%s", full.c_str());
            path.source = kModPaths;
            path.mod_source = id;
            path.valid = true;
            return path;
        }
    }
    const int folder = DataFolder(script, set == kOriginal);
    if (folder != -1) {
        At(vanilla_data_paths.paths[folder], script, &full);
        FormatString(path.resolved, kPathSize, "%s", full.c_str());
        path.source = kDataPaths;
        path.mod_source = vanilla_data_paths.mod_path_ids[folder];
        path.valid = true;
    }
    return path;
}

ScriptSet SetFor(const std::string& name) {
    const std::string script = Clean(name);
    std::lock_guard<std::recursive_mutex> hold(g_lock);
    auto failed = g_failed.find(IsFighter(script) ? "fighters" : script);
    if (failed != g_failed.end()) {
        return (ScriptSet)failed->second;
    }
    auto known = g_sets.find(script);
    if (known != g_sets.end()) {
        return (ScriptSet)known->second;
    }
    ScriptSet set = kNormal;
    if (AnyOtherMods() && !IsOurs(script)) {
        bool touched = Touched(script);
        if (IsFighter(script)) {
            for (const char* fighter : kFighters) {
                touched = touched || Touched(script_dir_path + fighter);
            }
        }
        if (touched) {
            set = kOriginal;
            LOGI << "Mods: " << script << " is put together from the mods' files and the original game's" << std::endl;
        }
    }
    g_sets[script] = set;
    return set;
}

bool FromMod(const Path& path) {
    return path.isValid() && !ForThisGame(path.GetModsource());
}

bool FromMod(const std::string& file) {
    for (int i = 0; i < mod_paths.num_paths; ++i) {
        if (StartsWith(file, mod_paths.paths[i]) && !ForThisGame(mod_paths.mod_path_ids[i])) {
            return true;
        }
    }
    return false;
}

bool ScriptFailed(const std::string& name, const std::string& why) {
    const std::string script = Clean(name);
    std::lock_guard<std::recursive_mutex> hold(g_lock);
    const ScriptSet set = SetFor(script);
    if (set == kPure || mod_paths.num_paths == 0) {
        return false;
    }
    // Whose files were in it (all mods count in the normal set: only those made for this game are there)
    std::string mods;
    const std::string* first = nullptr;
    const std::map<std::string, Path> files = FilesOf(script, set == kOriginal ? &InOriginalSet : set == kMixed ? &InMixedSet : &InNormalSet);
    for (const auto& file : files) {
        ModInstance* mod = file.second.isValid() ? ModLoading::Instance().GetMod(file.second.GetModsource()) : nullptr;
        if (mod == nullptr || mod->IsCore()) {
            continue;
        }
        const std::string mod_name = mod->name.str();
        if (mods.find(mod_name) == std::string::npos) {
            mods += (mods.empty() ? "" : ", ") + mod_name;
        }
        first = first == nullptr ? &file.first : first;
    }
    if (mods.empty()) {
        return false;
    }
    const bool fighter = IsFighter(script);
    const bool have_ours = DataFolder(script, false) != -1;
    ScriptSet next = kPure;
    if (set == kOriginal && !fighter) {
        next = kMixed;
    } else if (!have_ours) {
        LOGE << "Mods: " << script << " (" << mods << ") doesn't work with this version of the game:\n" << why << std::endl;
        return false;
    }
    g_failed[fighter ? "fighters" : script] = next;
    LOGE << "Mods: " << script << " with files of " << mods << " doesn't compile, trying " << (next == kMixed ? "our files with them" : "ours alone")
         << ":\n" << why << std::endl;
    if (next == kPure && g_failures.count(mods) == 0) {
        g_failures[mods] = *first;
        DisplayError("A mod doesn't work with this version",
                     ("\"" + mods + "\" has scripts that don't work with this version of the game, so the game uses its own:\n\n" + why).c_str(), _ok);
    }
    return true;
}

bool SkipShader(const char* path, const ModID& mod) {
    if (strncmp(path, "Data/GLSL/", 10) != 0 || ForThisGame(mod)) {
        return false;
    }
    return ShaderStaysOurs(Clean(path));
}

bool FindShaderInclude(const char* path, const std::string& shader_file, char* buf, int buf_size) {
    if (!FromMod(shader_file)) {
        return FindFilePath(path, buf, buf_size, kDataPaths | kModPaths, false) != -1;
    }
    std::string full;
    for (int i = 0; i < mod_paths.num_paths; ++i) {
        if (At(mod_paths.paths[i], path, &full)) {
            FormatString(buf, buf_size, "%s", full.c_str());
            return true;
        }
    }
    const int folder = DataFolder(path, true);
    if (folder == -1) {
        return false;
    }
    At(vanilla_data_paths.paths[folder], path, &full);
    FormatString(buf, buf_size, "%s", full.c_str());
    return true;
}

Effects EffectsOf(const ModInstance& mod) {
    std::lock_guard<std::recursive_mutex> hold(g_lock);
    auto known = g_effects.find(mod.path);
    if (known != g_effects.end() && !mod.path.empty()) {
        return known->second;
    }
    Effects effects;
    effects.made_for_this = mod.MadeForThis();
    effects.level_hooks = !mod.level_hook_files.empty();
    if (mod.path.empty()) {  // (not downloaded yet)
        return effects;
    }
    std::set<std::string> fighters;
    for (const char* fighter : kFighters) {
        for (const auto& file : FilesOf(script_dir_path + fighter, &InMod, &mod)) {
            fighters.insert(file.first);
        }
    }
    for (const std::string& file : FilesUnder(mod, "Data/Scripts")) {
        if (file.size() < 3 || Lower(file.substr(file.size() - 3)) != ".as") {
            continue;
        }
        std::string full;
        if (At(mod.path.c_str(), file, &full) && SameAsOriginal(file, full)) {
            continue;
        }
        if (IsOurs(file)) {
            effects.menus_left_out += 1;
        } else if (fighters.count(file) != 0) {
            effects.fighters = true;
        } else if (DataFolder(file, true) != -1) {
            effects.game_scripts = true;
            // (every machine has the same mods, so an old script is the same one everywhere: it only matters online where ours does more there)
            std::string ours;
            const int folder = DataFolder(file, false);
            effects.online_scripts = effects.online_scripts || !StartsWith(file, script_dir_path + "hotspots/") ||
                                     (At(vanilla_data_paths.paths[folder], file, &ours) && ReadText(ours).find("Online_") != std::string::npos);
        } else if (!effects.fighters) {
            effects.fighters = FilesOf(file, &InMod, &mod).count(script_dir_path + "aschar.as") != 0;
        }
    }
    for (const std::string& file : FilesUnder(mod, "Data/GLSL")) {
        if (DataFolder(file, false) != -1 && ShaderStaysOurs(file)) {
            effects.shaders_left_out += 1;
        }
    }
    g_effects[mod.path] = effects;
    return effects;
}

bool FitsOnline(const ModInstance& mod) {
    const Effects effects = EffectsOf(mod);
    return effects.made_for_this || (!effects.fighters && !effects.online_scripts && !effects.level_hooks);
}

std::string Describe(const ModInstance& mod) {
    const Effects effects = EffectsOf(mod);
    if (effects.made_for_this) {
        return "";
    }
    std::string text;
    if (effects.fighters) {
        text += "Has fighting scripts for the original game: everyone fights as in the original while it's on. ";
    }
    if (effects.online_scripts) {
        text += "Changes the game's level scripts: some new features may be missing. ";
    }
    if (effects.shaders_left_out > 0) {
        text += "Its shaders are for the original renderer and are left out. ";
    }
    if (effects.menus_left_out > 0) {
        text += "Its menus are for the original game and are left out. ";
    }
    std::lock_guard<std::recursive_mutex> hold(g_lock);
    for (const auto& failure : g_failures) {
        if (failure.first.find(mod.name.str()) != std::string::npos) {
            text += "Its scripts don't work with this version, the game uses its own. ";
        }
    }
    return text;
}

std::string NewsForMenu() {
    std::string fighters, scripts, left_out, ids;
    for (ModInstance* mod : ModLoading::Instance().GetAllMods()) {
        if (!mod->IsActive() || mod->IsCore() || mod->MadeForThis()) {
            continue;
        }
        const Effects effects = EffectsOf(*mod);
        const std::string name = "\n  " + mod->name.str();
        if (effects.fighters) {
            fighters += name;
        } else if (effects.online_scripts) {
            scripts += name;
        } else if (effects.menus_left_out + effects.shaders_left_out > 0) {
            left_out += name;
        } else {
            continue;
        }
        ids += mod->id.str() + ";";
    }
    if (ids == config["mods_told"].str()) {
        return "";
    }
    config.GetRef("mods_told") = ids;
    std::string text;
    if (!fighters.empty()) {
        text += "Fighting as in the original game, without the new AI, while these are on:" + fighters;
    }
    if (!scripts.empty()) {
        text += (text.empty() ? "" : "\n\n") + std::string("Some new features may be missing with:") + scripts;
    }
    if (!left_out.empty()) {
        text += (text.empty() ? "" : "\n\n") + std::string("Old shaders or menus are left out of:") + left_out;
    }
    return text;
}

std::string ContentDigest(const ModInstance& mod) {
    std::lock_guard<std::recursive_mutex> hold(g_lock);
    auto known = g_digests.find(mod.path);
    if (known != g_digests.end()) {
        return known->second;
    }
    uint64_t hash = 14695981039346656037ull;  // FNV-1a
    for (const std::string& file : FilesUnder(mod, "", true)) {
        if (file.find("thumbs.db") != std::string::npos || file.find("desktop.ini") != std::string::npos) {
            continue;
        }
        for (unsigned char c : file + "\n") {
            hash = (hash ^ c) * 1099511628211ull;
        }
    }
    char text[9];
    snprintf(text, sizeof(text), "%08x", (unsigned)(hash ^ (hash >> 32)));
    g_digests[mod.path] = text;
    return text;
}

void ModsChanged() {
    std::lock_guard<std::recursive_mutex> hold(g_lock);
    g_sets.clear();
    g_failed.clear();
    g_failures.clear();
    g_effects.clear();
    g_digests.clear();
}

bool OfferStartWithoutMods() {
    const std::string names = ReadText(GuardFile());
    if (names.empty()) {
        return false;
    }
    Finished();
    LOGW << "The last start or level load with mods didn't finish: " << names << std::endl;
    int button = config["test_mods_off"].toBool() ? 1 : 0;  // (the test's answer)
    if (!config["no_dialogues"].toBool()) {
        const std::string text = "The game didn't finish loading last time, with these mods on:\n\n" + names +
                                 "\n\nStart without mods? You can turn them on again in the Mods menu.";
        const SDL_MessageBoxButtonData buttons[] = {{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Keep the mods"},
                                                    {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Start without mods"}};
        const SDL_MessageBoxData box = {SDL_MESSAGEBOX_WARNING, NULL, "Overgrowth Online", text.c_str(), 2, buttons, NULL};
        if (SDL_ShowMessageBox(&box, &button) != 0) {
            button = 0;
        }
    }
    g_without_mods = button == 1;
    LOGI << "Mods: starting " << (g_without_mods ? "without" : "with") << " them" << std::endl;
    return g_without_mods;
}

bool StartsOff(const std::string& mod_id) {
    return g_without_mods && g_put_off.insert(mod_id).second;
}

void Loading() {
    const std::string names = NamesOfActive();
    if (names.empty()) {
        return;
    }
    if (FILE* file = my_fopen(GuardFile().c_str(), "wb")) {
        fwrite(names.data(), 1, names.size(), file);
        fclose(file);
    }
    g_frames = 0;
}

void Frame() {
    if (g_frames >= 0 && ++g_frames > 120) {
        Finished();
    }
}

void Finished() {
    g_frames = -1;
    std::error_code ignored;
    std::filesystem::remove(std::filesystem::u8path(GuardFile()), ignored);
}

}  // namespace ModGuard
