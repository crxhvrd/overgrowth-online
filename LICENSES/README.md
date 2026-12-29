# Which license applies

| Part | License |
|---|---|
| Everything not marked otherwise | [Apache-2.0](../LICENSE) |
| Files that say so in their header, or are listed below | [GNU GPL, version 3](../LICENSE-GPL.txt), with [additional permissions](GPL-additional-permissions.md) |
| Ground and bark pictures in `Data/Textures/OvergrowthOnline/ground/` and `.../bark/` | Made from scans by [Poly Haven](https://polyhaven.com), CC0: free for any use |
| Third-party libraries | Their own, see [THIRD_PARTY.txt](../Tools/package/THIRD_PARTY.txt) |

The GPL parts are open source. You may use, change and pass them on, also for money. If you pass on the game or another project with them in it, changed or not, it has to come with its source code under the GPL as well, and the copyright notices have to stay. The Apache-2.0 parts can still be used on their own under Apache-2.0.

Versions up to and including 0.53.0 were published under Apache-2.0 only. From 0.60.0 to 0.62.0, the files below were under PolyForm Strict 1.0.0. The GPL applies to them in versions after 0.62.0.

## Contributing

What you offer to Overgrowth Online, for example as a pull request, comes under the license of the file it changes. New files say which one they are under. You keep your copyright. For the GPL parts, you confirm that the change is yours to give, and you also let crxhvrd publish and license it under other terms, for good and free of charge.

## Files under the GPL

They all have the header below; this list is only an overview. Files that can't have a header, such as textures, are named here.

- Weather that changes by itself: `Source/Weather/`, `Data/GLSL/weather_front.glsl`, `Data/Scripts/gameplay/fronts.as`
- Rain, wet ground, wind and falling leaves: `Source/Weather/`, `Data/GLSL/weather_ground.glsl`, `Data/GLSL/weather_wind.glsl`, `Data/GLSL/falling.vert`, `Data/GLSL/falling.frag`
- Lightning, volumetric fog and rainbows: `Source/Weather/`, `Data/GLSL/weather_air.glsl`, `Data/GLSL/weather_sky.vert`, `Data/GLSL/weather_sky.frag`, `Data/GLSL/weather_fog.vert`, `Data/GLSL/weather_fog.frag`
- Grass that is pushed over and swings back: `Source/Weather/meadow.h`, `Source/Weather/meadow.cpp`, `Source/Weather/bodyparts.h`
- Fur: `Source/Graphics/fur.h`, `Source/Graphics/fur.cpp`, `Data/GLSL/fur.glsl`, `Data/Fur/`
- Rain and snow on characters: `Source/Weather/onbody.h`, `Source/Weather/onbody.cpp`, `Data/GLSL/weather_body.glsl`
- Seasons, and winter: `Source/Weather/season.h`, `Source/Weather/season.cpp`, `Source/Weather/winter.h`, `Source/Weather/winter.cpp`, `Data/Scripts/gameplay/seasons.as`, `Data/Scripts/gameplay/season_names.as`, `Data/Scripts/gameplay/sessions.as`, `Data/Scripts/gameplay/moon.as`, `Data/GLSL/moon.glsl`
- Controllers: vibration, adaptive triggers, light bar, button icons, moving through the menus: `Source/UserInput/gamepad.h`, `Source/UserInput/gamepad.cpp`, `Data/Scripts/pad_menu.as`, `Data/Scripts/gameplay/pad_feel.as`, `Data/Fonts/gamepad.ttf`, `Tools/make_gamepad_font.py`
- Water of the generated maps and the camp: waves, ripples, currents, ice, swimming: `Source/Water/`, `Data/GLSL/water_surface.glsl`, `Data/GLSL/water_look.glsl`, `Data/GLSL/water_ice_snow.glsl`, `Data/GLSL/water_near.glsl`, `Data/GLSL/water_shore.glsl`, `Data/GLSL/water_foam.glsl`, `Data/Scripts/gameplay/water.as`
- Snow that falls, lies and gives way: `Source/Weather/snow.h`, `Source/Weather/snow.cpp`, `Data/GLSL/weather_snow.glsl`, `Data/GLSL/weather_snow_map.glsl`
- Sand that keeps footprints: `Source/Weather/sand.h`, `Source/Weather/sand.cpp`, `Data/GLSL/weather_sand.glsl`
- Far trees as pictures: `Source/MapGen/card_baker.h`, `Source/MapGen/card_baker.cpp`, `Data/GLSL/tree_card.glsl`
- Reflections in a pass of their own: `Source/Graphics/mirror_pass.h`, `Source/Graphics/mirror_pass.cpp`, `Data/GLSL/mirror_pass.glsl`, `Data/GLSL/mirror_spread.vert`, `Data/GLSL/mirror_spread.frag`
- Ray traced soft light at half size: `Data/GLSL/rt_grid.glsl`, `Data/GLSL/rt_half.glsl`, `Data/GLSL/rt_half.comp`
- Bounced light without ray tracing: `Source/Graphics/distance_shape.h`, `Source/Graphics/distance_shape.cpp`, `Source/Graphics/light_field.h`, `Source/Graphics/light_field.cpp`, `Source/Graphics/Vulkan/vk_field.h`, `Source/Graphics/Vulkan/vk_field.cpp`, `Data/GLSL/gi_field_build.comp`, `Data/GLSL/gi_field.comp`
- Far meadows: `Source/Weather/far_meadow.h`, `Source/Weather/far_meadow.cpp`, `Data/GLSL/far_meadow.glsl`
- Rocks laid with a scan: `Data/GLSL/rock_scan.glsl`
- Light through snow, ice, leaves, moss and waves: `Data/GLSL/light_through.glsl`
- Making ground and bark materials from scans: `Tools/materials/make_ground.py`, `Tools/materials/make_bark.py`
- Bark on the trees: `Source/MapGen/bark.h`, `Source/MapGen/bark.cpp`
- Uneven ground: `Source/MapGen/land_uneven.cpp`, `Source/Weather/rough.h`, `Source/Weather/rough.cpp`, `Data/GLSL/weather_rough.glsl`
- Keeping mods for the original game working: `Source/Internal/mod_guard.h`, `Source/Internal/mod_guard.cpp`
- The check of what arrives over the network: `Source/Online/package_check.h`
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
// Copyright (c) <year> <author>
// SPDX-License-Identifier: GPL-3.0-only
// GNU GPL version 3 with additional permissions: see LICENSES/README.md
```
