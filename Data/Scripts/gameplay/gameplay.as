//-----------------------------------------------------------------------------
//           Name: gameplay/gameplay.as
//    Description: The game's own gameplay layer, run in every level beside the
//                 level's scripts (level.cpp): the HUD, finisher shots and
//                 first person, weather, cheats. The HUD, the camera and the
//                 Insane AI have their pages in Settings (settings.as); Cheats
//                 and Weather are screens of the pause menu (cheats_menu.as,
//                 in the level's script), which says what to do ("cheat_do").
//-----------------------------------------------------------------------------

#include "gameplay/cheat_lists.as"
#include "gameplay/online_role.as"
#include "gameplay/hud_layer.as"
#include "gameplay/hud_art.as"
#include "gameplay/hud.as"
#include "camera_presets.as"
#include "gameplay/finisher.as"
#include "gameplay/spawn.as"
#include "gameplay/cheats.as"
#include "gameplay/weather.as"
#include "gameplay/fronts.as"
#include "gameplay/season_names.as"
#include "gameplay/seasons.as"
#include "gameplay/sessions.as"
#include "gameplay/moon.as"

bool menu_open = false;  // the Cheats or the Weather screen is open
bool pause_open = false;  // those, the pause menu or the settings

void Init(string level_name) {
    StorageSetInt32("cheat_menu", 0);
    StorageSetInt32("weather_menu", 0);
    StorageSetInt32("pause_menu", 0);
    FrontsInit();
    YearInit();
}

// Tell every enemy to read its settings again now, not within half a second
void NotifyBrains() {
    for(int i = 0, len = GetNumCharacters(); i < len; ++i) {
        ReadCharacter(i).ReceiveScriptMessage("aio_settings_changed");
    }
}

void Update(int is_paused) {
    menu_open = StorageGetInt32("cheat_menu") != 0;
    pause_open = StorageHasInt32("pause_menu") && StorageGetInt32("pause_menu") != 0;
    CheatUpdate();
    FinisherUpdate();
    // (its page open: paused, the sky and the rain go on behind it, cheats_menu.as)
    WeatherUpdate(StorageHasInt32("weather_menu") && StorageGetInt32("weather_menu") != 0 ? 0 : is_paused);
}

void ReceiveMessage(string message) {
    if(OnlineRoleReceive(message)) {
        return;
    }

    if(message.length() > 9 && message.substr(0, 9) == "cheat_do ") {
        CheatDo(message);
        return;
    }

    HudFeedReceive(message);
    CheatReceive(message);
    FinisherReceive(message);
    WeatherReceive(message);
}

void DrawGUI() {
    HudDraw();
}
