# Which license applies

| Part | License |
|---|---|
| Everything not marked otherwise | [Apache-2.0](../LICENSE) |
| Files that say so in their header, or are listed below | [PolyForm Strict 1.0.0](PolyForm-Strict-1.0.0.md) with [additional permissions](Additional-Permissions.md) |
| Third-party libraries | Their own, see [THIRD_PARTY.txt](../Tools/package/THIRD_PARTY.txt) |

PolyForm Strict is not an open source license. You may read those files and play the game with them, but not copy them into another project, port or rewrite them for one (in any programming language), change them or pass them on, except as the additional permissions say.

What was published under Apache-2.0, up to and including 0.53.0, stays under it.

## Files under PolyForm Strict

They all have the header below; this list is only an overview. Files that can't have a header, such as textures, are named here.

- Weather that changes by itself: `Source/Weather/`, `Data/GLSL/weather_front.glsl`, `Data/Scripts/gameplay/fronts.as`
- Rain, wet ground, wind and falling leaves: `Source/Weather/`, `Data/GLSL/weather_ground.glsl`, `Data/GLSL/weather_wind.glsl`, `Data/GLSL/falling.vert`, `Data/GLSL/falling.frag`
- Lightning, volumetric fog and rainbows: `Source/Weather/`, `Data/GLSL/weather_air.glsl`, `Data/GLSL/weather_sky.vert`, `Data/GLSL/weather_sky.frag`, `Data/GLSL/weather_fog.vert`, `Data/GLSL/weather_fog.frag`
- Grass that is pushed over and swings back: `Source/Weather/meadow.h`, `Source/Weather/meadow.cpp`, `Source/Weather/bodyparts.h`
- Rain and snow on characters: `Source/Weather/onbody.h`, `Source/Weather/onbody.cpp`, `Data/GLSL/weather_body.glsl`
- Seasons, and winter: `Source/Weather/season.h`, `Source/Weather/season.cpp`, `Source/Weather/winter.h`, `Source/Weather/winter.cpp`, `Data/Scripts/gameplay/seasons.as`, `Data/Scripts/gameplay/season_names.as`, `Data/Scripts/gameplay/sessions.as`, `Data/Scripts/gameplay/moon.as`, `Data/GLSL/moon.glsl`
- Controllers: vibration, adaptive triggers, light bar, button icons, moving through the menus: `Source/UserInput/gamepad.h`, `Source/UserInput/gamepad.cpp`, `Data/Scripts/pad_menu.as`, `Data/Scripts/gameplay/pad_feel.as`, `Data/Fonts/gamepad.ttf`, `Tools/make_gamepad_font.py`
- Water of the generated maps and the camp: waves, ripples, currents, ice, swimming: `Source/Water/`, `Data/GLSL/water_surface.glsl`, `Data/GLSL/water_look.glsl`, `Data/GLSL/water_ice_snow.glsl`, `Data/GLSL/water_near.glsl`, `Data/GLSL/water_shore.glsl`, `Data/GLSL/water_foam.glsl`, `Data/Scripts/gameplay/water.as`
- Snow that falls, lies and gives way: `Source/Weather/snow.h`, `Source/Weather/snow.cpp`, `Data/GLSL/weather_snow.glsl`, `Data/GLSL/weather_snow_map.glsl`
- Sand that keeps footprints: `Source/Weather/sand.h`, `Source/Weather/sand.cpp`, `Data/GLSL/weather_sand.glsl`
- Uneven ground: `Source/MapGen/land_uneven.cpp`, `Source/Weather/rough.h`, `Source/Weather/rough.cpp`, `Data/GLSL/weather_rough.glsl`
- The greens of all plants as one family: `Data/GLSL/plant_green.glsl`
- Puddles that mirror the last frame: `Source/Graphics/last_frame.*`, `Data/GLSL/screen_mirror.glsl`
- The online camp by the lake: `Data/Levels/OvergrowthOnline/camp_lake.xml` and the files named `camp_lake` in `Data/Textures/Terrain/OvergrowthOnline/`, `Data/Models/OvergrowthOnline/` and `Data/Objects/OvergrowthOnline/`; `Tools/camp/camp_land.cpp`, `Tools/camp/build_camp.py`
- The loading screen at the start: `Source/Main/startup_screen.h`, `Source/Main/startup_screen.cpp`
- The menus' own controls and pictures: `Data/Scripts/ink_menu.as`, `Data/Textures/OvergrowthOnline/ui/`, `Tools/make_menu_textures.py`
- The in-game HUD's pictures, bars and name tags: `Data/Scripts/gameplay/hud_art.as`, `Tools/make_hud_textures.py`
- Checking scripts and drawing menus without the game: `Source/Testing/script_check.h`, `Source/Testing/script_check.cpp`, `Tools/draw_menus.py`

## Header for such a file

Only for new files made entirely for Overgrowth Online. Never for Wolfire's files, or for files with code from them or from another project.

```cpp
// Copyright (c) <year> crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
```
