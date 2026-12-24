// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
#include "script_check.h"

#include <Compat/platformsetup.h>
#include <GUI/IMUI/imui.h>
#include <GUI/IMUI/imui_script.h>
#include <GUI/scriptable_ui.h>
#include <Game/characterscript.h>
#include <Game/levelset_script.h>
#include <Game/savefile_script.h>
#include <Game/level.h>
#include <Graphics/font_renderer.h>
#include <Graphics/graphics.h>
#include <Graphics/hudimage.h>
#include <Graphics/text.h>
#include <Internal/config.h>
#include <Internal/filesystem.h>
#include <Internal/levelxml_script.h>
#include <Internal/locale.h>
#include <Internal/modloading.h>
#include <Internal/profiler.h>
#include <Main/engine.h>
#include <Main/scenegraph.h>
#include <Memory/allocation.h>
#include <Scripting/angelscript/ascollisions.h>
#include <Scripting/angelscript/ascontext.h>
#include <Scripting/angelscript/asfuncs.h>
#include <UserInput/gamepad.h>
#include <UserInput/input.h>

#include <cstdio>
#include <angelscript.h>
#include <SDL.h>

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <vector>

extern Allocation alloc;
extern Config config;
extern std::string script_dir_path;
extern bool config_values_only;
extern ProfilerContext* g_profiler_ctx;

void AttachScriptableUI(ASContext* as_context, ScriptableUI* sui);  // (scriptable_ui.cpp)

namespace {

// (as ScriptableUI::Initialize)
void GiveMenu(ASContext* ctx, HUDImages* images) {
    AttachTextCanvasTextureToASContext(ctx);
    AttachStringConvert(ctx);
    AttachIMUI(ctx);
    AttachScreenWidth(ctx);
    images->AttachToContext(ctx);
    AttachLevelSet(ctx);
    AttachLevelXML(ctx);
    AttachUIQueries(ctx);
    AttachTokenIterator(ctx);
    static ScriptableUI* ui = (ScriptableUI*)calloc(1, sizeof(ScriptableUI));  // (its address alone)
    AttachScriptableUI(ctx, ui);
    AttachSimpleFile(ctx);
    AttachLocale(ctx);
    AttachIMGUI(ctx);
    AttachIMGUIModding(ctx);
    AttachInterlevelData(ctx);
    AttachEngine(ctx);
    AttachOnline(ctx);
    AttachSaveFile(ctx, &Engine::Instance()->save_file_);
    for (const char* f : {"void Initialize()", "bool CanGoBack()", "void Dispose()", "void DrawGUI()", "void Update()"}) {
        ctx->RegisterExpectedFunction(f, true);
    }
}

// (as Level::Initialize)
void GiveLevel(ASContext* ctx, SceneGraph* scene, HUDImages* images, CharacterScriptGetter* getter, ASCollisions* collisions) {
    AttachASNetwork(ctx);
    AttachUIQueries(ctx);
    AttachActiveCamera(ctx);
    AttachScreenWidth(ctx);
    AttachPhysics(ctx);
    AttachEngine(ctx);
    AttachScenegraph(ctx, scene);
    AttachMessages(ctx);
    AttachStringConvert(ctx);
    AttachTextCanvasTextureToASContext(ctx);
    AttachLevel(ctx);
    AttachInterlevelData(ctx);
    AttachIMUI(ctx);
    AttachPlaceholderObject(ctx);
    AttachTokenIterator(ctx);
    AttachSimpleFile(ctx);
    AttachLocale(ctx);
    AttachUndo(ctx);
    AttachIMGUI(ctx);
    AttachIMGUIModding(ctx);
    AttachOnline(ctx);
    images->AttachToContext(ctx);
    AttachSaveFile(ctx, &Engine::Instance()->save_file_);
    getter->AttachToScript(ctx, "character_getter");
    collisions->AttachToContext(ctx);
    ctx->RegisterExpectedFunction("void Init(string level_name)", true);
}

}  // namespace

namespace {

// A script with a level's or a menu's functions; null if it doesn't compile
ASContext* Compile(const std::string& name) {
    const Path path = FindFilePath((name.compare(0, 5, "Data/") == 0 ? name : "Data/Scripts/" + name).c_str(), kDataPaths | kModPaths);
    if (!path.isValid()) return NULL;
    // (all kept: the process ends right after. A scene and a level of zeros, for their addresses alone)
    static SceneGraph* scene = NULL;
    if (!scene) {
        scene = (SceneGraph*)calloc(1, sizeof(SceneGraph));
        scene->level = (Level*)calloc(1, sizeof(Level));
    }
    std::ifstream text(path.GetFullPath());
    const std::string code((std::istreambuf_iterator<char>(text)), std::istreambuf_iterator<char>());
    const bool in_level = code.find("void Initialize()") == std::string::npos;  // (a menu's own; level.as and those a level names have Init alone)
    ASData data;
    data.scenegraph = in_level ? scene : NULL;
    data.gui = NULL;
    ASContext* ctx = new ASContext("script_check", data);
    HUDImages* images = new HUDImages();
    if (in_level) {
        GiveLevel(ctx, scene, images, new CharacterScriptGetter(), new ASCollisions(scene));
    } else {
        GiveMenu(ctx, images);
    }
    return ctx->LoadScript(path) ? ctx : NULL;
}

int DrawMenus(const std::string& list) {
    IMUIPaper::on = true;
    std::ifstream file(list);
    std::string line;
    int bad = 0;
    while (std::getline(file, line)) {
        const size_t a = line.find('|'), b = line.find('|', a + 1);
        if (line.empty() || line[0] == '#' || b == std::string::npos) continue;
        const std::string name = line.substr(0, a);
        ASContext* ctx = Compile(line.substr(a + 1, b - a - 1));
        IMUIPaper::lines.clear();
        Graphics::Instance()->window_dims[0] = 2560;  // (a job before may have changed the resolution)
        Graphics::Instance()->window_dims[1] = 1440;
        printf("DRAW %s\n", name.c_str());
        fflush(stdout);
        bool ok = ctx != NULL;
        for (const std::string& code : {line.substr(b + 1), std::string("imGUI.update(); imGUI.update(); imGUI.render();")}) {
            if (!ok) break;
            ctx->angelscript_error_string.clear();
            const int r = ctx->Execute(code);
            ok = r == asEXECUTION_FINISHED;
            if (ok) continue;
            asIScriptFunction* at = r == asEXECUTION_EXCEPTION ? ctx->ctx->GetExceptionFunction() : NULL;
            printf("  ERR: %d %s%s, %s line %d\n", r, ctx->angelscript_error_string.c_str(), at ? ctx->ctx->GetExceptionString() : "",
                   at ? at->GetDeclaration() : "", at ? ctx->ctx->GetExceptionLineNumber() : 0);
        }
        std::ofstream out(list + "." + name + ".json");
        out << "[";
        for (size_t i = 0; i < IMUIPaper::lines.size(); ++i) out << (i ? ",\n" : "") << IMUIPaper::lines[i];
        out << "]\n";
        printf("MENU %s %s: %d things\n", ok ? "ok " : "BAD", name.c_str(), (int)IMUIPaper::lines.size());
        fflush(stdout);
        bad += ok ? 0 : 1;
    }
    return bad;
}

}  // namespace

int CheckScripts(const std::string& names, const std::string& draw, const char* program, const char* write_dir, const char* working_dir) {
    alloc.Init();
    static ProfilerContext profiler;
    profiler.Init(&alloc.stack);
    g_profiler_ctx = &profiler;
    SetUpEnvironment((char*)program, write_dir, working_dir);
    std::ifstream defaults(FindFilePath("Data/defaults.txt", kDataPaths).GetFullPath());
    config.Load(defaults);  // (from a stream: it has no file of its own that could be written)
    config.GetRef("no_dialogues") = true;
    Engine::UseInstance(new Engine());  // (never started: the scripts want its address and the data kept between levels)
    if (const char* pad = getenv("OGMP_PAD")) {  // (xbox or playstation: as with a controller in the hand)
        Input::pretend_controller = true;
        config.GetRef("gamepad_icons") = pad;
        Gamepad::ReadConfig(config);
    }
    script_dir_path = "Data/Scripts/";
    config_values_only = true;
    SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);  // (the settings ask for the monitor's resolutions)
    SDL_InitSubSystem(SDL_INIT_VIDEO);
    static FontRenderer fonts;
    FontRenderer::Instance(&fonts);
    Graphics::Instance()->window_dims[0] = 2560;
    Graphics::Instance()->window_dims[1] = 1440;
    ModLoading::Instance().Initialize();
    ModLoading::Instance().InitMods();
    int bad = 0;
    std::stringstream list(names);
    std::string name;
    while (std::getline(list, name, ',')) {
        const bool ok = Compile(name) != NULL;
        printf("SCRIPT %s %s\n", ok ? "ok " : "BAD", name.c_str());
        fflush(stdout);
        bad += ok ? 0 : 1;
    }
    return bad + (draw.empty() ? 0 : DrawMenus(draw));
}
