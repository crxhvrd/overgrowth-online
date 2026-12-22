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
#include "gameplay/hud.as"
#include "camera_presets.as"
#include "gameplay/finisher.as"
#include "gameplay/spawn.as"
#include "gameplay/cheats.as"
#include "gameplay/weather.as"

bool menu_open = false;  // the Cheats or the Weather screen is open

void Init(string level_name) {
    StorageSetInt32("cheat_menu", 0);
}

// Tell every enemy to read its settings again now, not within half a second
void NotifyBrains() {
    for(int i = 0, len = GetNumCharacters(); i < len; ++i) {
        ReadCharacter(i).ReceiveScriptMessage("aio_settings_changed");
    }
}

void Update(int is_paused) {
    menu_open = StorageGetInt32("cheat_menu") != 0;
    CheatUpdate();
    FinisherUpdate();
    WeatherUpdate(is_paused);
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
