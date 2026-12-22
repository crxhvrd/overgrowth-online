<div align="center">

# Overgrowth Online

A deep modification of the Phoenix Engine, the open-source engine behind<br>
[Wolfire Games' Overgrowth](https://overgrowth.wolfire.com). Free and community-made.

[![Latest release](https://img.shields.io/github/v/release/crxhvrd/overgrowth-online?label=download&style=for-the-badge&color=2ea44f)](https://github.com/crxhvrd/overgrowth-online/releases/latest)
![Windows 64-bit](https://img.shields.io/badge/Windows-64--bit-0078d4?style=for-the-badge)
[![License](https://img.shields.io/badge/code-Apache--2.0-lightgrey?style=for-the-badge)](LICENSE)

[Install](#install) •
[Play online](#play-online) •
[Generated maps](#generated-maps) •
[Insane AI](#the-insane-difficulty) •
[Graphics](#graphics) •
[Mods](#mods) •
[Help](#questions-and-problems) •
[For developers](#for-developers)

<img src="Docs/Images/hero.jpg" alt="A generated coast in Overgrowth Online" width="100%">

</div>

> [!NOTE]
> You need your own copy of [Overgrowth on Steam](https://store.steampowered.com/app/25000/Overgrowth/). Overgrowth Online is unofficial, and is not affiliated with or endorsed by Wolfire Games. It is a public test build in active development, so expect bugs.

## What you get

| | |
|---|---|
| **Online play** | Your character is simulated on your own machine, so the network adds no input lag. Other fighters arrive as compact streams of about 35 kbit/s each, and the defender's machine decides hits. The host checks every message it gets. |
| **Generated maps** | A seeded generator in C++ builds arenas and landscapes of about a square kilometre in seconds. The same seed gives the same map, to the last byte, on every PC. |
| **Insane AI** | A fourth difficulty with its own decision layer: it predicts whose blow lands first, tracks health and guard, and gives a group roles. |
| **Renderer** | Rebuilt on OpenGL 4.6 and Vulkan 1.3: SPIR-V shaders, GPU skinning, a reversed-Z float depth buffer and TAA. Vulkan adds DLSS, FSR 3.1 and ray tracing. |
| **Multithreading** | Culling, draw lists, grass, particles, physics positions, the ray-tracing scene and the AI's path searches run on all processor cores. Originally almost everything ran on one. |
| **Materials** | Physically based roughness, metalness and occlusion on generated maps, with parallax from height maps. Any mod can use them. |
| **Built-in tools** | Cheats, weather and time of day in the pause menu, and settings pages for the HUD, the camera and the AI. |

No friends online? The story, the arena with bots and the generated maps can all be played alone.

## Install

**You need:** Overgrowth on Steam, 64-bit Windows, and Steam running. Everyone you play with needs the same version of Overgrowth Online.

1. Download the zip from the [latest release](https://github.com/crxhvrd/overgrowth-online/releases/latest) and extract it.
2. Close Overgrowth and run **`install.bat`**. It finds the game through Steam.
3. Start Overgrowth from Steam as usual.

**Want the normal game?** Hold <kbd>Shift</kbd> while it starts. The original stays installed, and Overgrowth Online keeps its own settings and mods.

<details>
<summary><b>The installer can't find the game</b></summary>

Tell it where the game is:

```bat
install.bat "D:\SteamLibrary\steamapps\common\Overgrowth"
```

In Steam, right-click Overgrowth > Manage > Browse local files shows the folder. If the installer doesn't work at all, `README.txt` in the zip explains how to install by hand.
</details>

<details>
<summary><b>Uninstall</b></summary>

Close Overgrowth and run `uninstall.bat`. Steam's "Verify integrity of game files" also restores the original game.
</details>

## Play online

<img src="Docs/Images/camp.jpg" alt="The camp, where players gather" width="100%">

**Main menu > Multiplayer** has three choices: host a camp, join a game (public games, Steam friends or direct IP) and your character.

A **camp** is a small level where everyone gathers as their own character. The host picks the next game on a card and starts it when the players are ready. Afterwards everyone returns to the camp, with the results on its board.

| Game | What it is |
|---|---|
| **Story co-op** | The campaigns' levels together, at a difficulty the host picks. Teammates can revive those who go down. |
| **Arena** | Free for all, two to four sides, or a duel ladder where the winner stays. Bots fill the empty places. |
| **Landscape** | A walk through a generated land. |
| **Build a level** | Several people in one editor, live. See [Building levels together](Docs/Building-Levels.md). |

<details>
<summary><b>More about the arena</b></summary>

- **Teams wear their colour:** dyed clothes and a soft edge light tell friend from foe without the HUD. The host can turn it down or off.
- **Match:** first to a number of points, a number of rounds, or minutes.
- **Bots** fight at any difficulty up to Insane.
- **Weapons:** 31 to choose from. One for everybody, random, random but all alike, one in the middle, those on the map, or none. Shields and a randomizer are optional.
- **A fair start:** opponents start out of throwing range where the arena has the room, and nothing can be thrown in the first 2 seconds.
</details>

<details>
<summary><b>More about hosting</b></summary>

- **Who may join:** public, friends or invite only, with an optional password, "Ask to join", and spectators.
- **The host can** kick, ban, or hand the camp over to another player with "Make host". Anyone can mute a player for themselves.
- **Presets** save a whole card of rules to use again.
- **Story characters:** everyone plays as their own character, or as the hero the level was made for.
- **Direct IP** needs UDP port 25744 open on the host, and shares the host's IP address with those who join.
</details>

## Generated maps

Pick one in the camp when you choose the next expedition. It takes a few seconds to make and is gone once played: the next one is new.

<table>
<tr>
<td width="50%"><img src="Docs/Images/arena.jpg" alt="A generated arena"></td>
<td width="50%"><img src="Docs/Images/landscape.jpg" alt="A generated landscape"></td>
</tr>
<tr>
<td><b>Arena:</b> an abandoned field in a dense forest. The outline, the light and the forest change, and so does the middle: a roofless farmhouse, a great old tree, a ruin, a dry pond or a giant fallen trunk.</td>
<td><b>Landscape:</b> about a square kilometre to walk. There are nine kinds, each with its own wood, season, hour and sky. There are no enemies or goals in them yet.</td>
</tr>
</table>

**The nine landscapes:** river valley, lake, rolling woods, lone mountain, dry canyons, long ridge, joined valleys, fen and sea coast.

<details>
<summary><b>How the generator works</b></summary>

- **Landscapes** are planned on a 1024 x 1024 grid, one height sample a metre: the land's form first, then water, paths, rock and plants. The terrain mesh is then thinned to far fewer triangles, and trees and stones are set down on that final surface.
- **Trees** are baked from the game's own models into separate trunks, leaves and distant versions, so a whole wood can be drawn.
- **Arenas** are checked before they are used: fair starts, closed borders and walkable ground.
- **The same on every PC:** the generator has its own random numbers and its own sine, cosine and powers, because the system's differ in the last digits between processors.
- **Online,** the host sends only a short recipe. Every player's game builds the map from it and compares a fingerprint of the files. If one comes out different, the host sends the files themselves.
</details>

## The Insane difficulty

Casual, Hardcore and Expert keep the original AI. **Insane** uses a new one. Among other things it:

- **Timing:** estimates when its blow and yours would land, and strikes when its own lands first.
- **Condition:** keeps count of its own and your health and guard, and retreats to heal when it has to.
- **Weapons:** picks up what it sees, throws weapons, and has separate behaviour for fighting with and against blades.
- **Awareness:** looks at every enemy around it before it rolls, dodges or gets up, and hears allies go down.
- **Movement:** jump kicks, wall kicks, ledge grabs, feints and fake retreats. A jump needs a reason, and an arc that arrives.
- **Teamwork:** when it outnumbers you, one holds your attention, one goes behind you, one cuts off your way out. A group falls back when its morale breaks.

Enemies are not equally good: each gets its own skill, from beginner to flawless. **It doesn't read your inputs.** Each of its habits can be switched off in Settings > Insane AI.

## Graphics

The game starts on OpenGL. For DLSS, FSR and ray tracing, choose **Vulkan** in Settings > Screen > Renderer and restart the game.

| Your graphics card | Try this |
|---|---|
| **No Vulkan 1.3** | Stay on OpenGL. TAA and MSAA work there. |
| **Any with Vulkan 1.3** | Vulkan with AMD FSR 3.1, for a higher frame rate or cleaner edges. |
| **GeForce RTX** | Vulkan with NVIDIA DLSS, or DLAA at full resolution. |
| **With ray tracing** | Settings > Ray Tracing: sun shadows, lamp shadows, ambient occlusion, reflections and global illumination, each with its own switch. Denoised by NVIDIA NRD, DLSS Ray Reconstruction or a built-in denoiser. |

If Vulkan can't start, the game goes back to OpenGL by itself. What has changed under the hood is in [Rendering compared to the original game](Docs/Rendering.md).

## Mods

Other mods are not guaranteed to work online and have not been tested.

- **To play online,** every enabled mod must declare online support. Most Workshop mods don't, so disable them first.
- **Everyone needs the same mods.** Only their names are compared, so make sure the versions match too.
- **Most likely to work:** mods that only add characters, weapons, maps or textures. Mods that replace the character scripts break online play.
- **The Overhaul mod is no longer needed.** Its AI, HUD, camera, weather and cheats are part of the game now.

<details>
<summary><b>For mod authors</b></summary>

- Declare online support with `<SupportsOnline>true</SupportsOnline>` in `mod.xml`. Nothing checks the claim, so test it.
- The network code relies on hooks in `aschar.as` and `enemycontrol.as`: a mod that replaces them breaks online play.
- Mods can send their own data online: see the [script API](Docs/Markdown/Overgrowth%20Online%20Script%20API.md).
- **Physically based materials:** put `<colour map>_pbr.png` beside a colour map (red occlusion, green roughness, blue metalness, alpha height) and add `#PBR` to a level's Custom Shader.
</details>

## Questions and problems

<details>
<summary><b>Does it change my normal game?</b></summary>

The installer puts a small launcher in place of `Overgrowth.exe` and keeps the original as `Overgrowth_stock.exe`. Your normal settings and mods are not touched: Overgrowth Online has its own in `Documents\Wolfire\OvergrowthOnline`. Hold <kbd>Shift</kbd> at the start for the normal game.
</details>

<details>
<summary><b>The Multiplayer menu won't open</b></summary>

An enabled mod probably doesn't declare online support. Disable your mods and try again.
</details>

<details>
<summary><b>I can't join my friend</b></summary>

Check that you both have the same version of Overgrowth Online, the same mods enabled, and Steam running. When joining by IP, the host needs UDP port 25744 open.
</details>

<details>
<summary><b>The first start on Vulkan is slow</b></summary>

The first time a level is loaded, some shaders are compiled for your graphics card. The results are saved, so later loads are faster.
</details>

<details>
<summary><b>Where are the cheats and the weather?</b></summary>

In the pause menu: god mode, healing, teleporting, spawning fighters, rain, snow and the time of day. Online, the host decides who may use cheats, and the weather is the same for everyone.
</details>

<details>
<summary><b>Does it run on Linux or macOS?</b></summary>

No, only on 64-bit Windows.
</details>

## New in 0.53.0

<img src="Docs/Images/night.jpg" alt="Moonlit clouds over a generated landscape" width="100%">

- **Volumetric clouds** (Vulkan): ray-marched through 3D noise every frame, a kilometre and more up. They drift with the wind, grow, change with the weather and shade the land, and you can fly through them with the free camera.
- **A computed sky:** its light is scattered through the air for the sun's height, so dawn, noon and dusk colour themselves. It lights the land, the haze and the ray tracing too.
- **Real nights:** the stars and the Milky Way come from NASA's star maps and turn around the sky's pole with the hour.
- **Eye adaptation:** the picture's average brightness sets the exposure. It opens slowly in the dark and closes a little in open sun.
- **New daylight:** strong, nearly white sunlight that fades bright surfaces toward white, a deep blue sky that pales toward the horizon, and distance haze that takes blue light first.
- **More natural woods and fields** on generated maps, with trees rooted properly on slopes.
- **Camera views on a key:** step through them with <kbd>V</kbd>.
- **Insane AI that knows wolves** and fights them differently.

## For developers

Only code is in this repository. The game's art, levels and sounds come from your own copy of Overgrowth.

| Page | What's in it |
|---|---|
| [Compiling](COMPILING.md) | Wolfire's guide to building the game. Overgrowth Online is built and tested on Windows only |
| [Rendering](Docs/Rendering.md) | What the new renderer does, against the original |
| [Networking](Docs/Networking.md) | How online play works, against Wolfire's 2021 prototype |
| [Building levels together](Docs/Building-Levels.md) | What builders can and can't do |
| [Script API](Docs/Markdown/Overgrowth%20Online%20Script%20API.md) | The online functions for mods |

## License and thanks

Based on [Overgrowth's source code](https://github.com/WolfireGames/overgrowth), released by Wolfire Games. Unless otherwise noted, the code is licensed under `Apache-2.0`; see [LICENSE](LICENSE). Third-party libraries keep their own licenses, listed in [THIRD_PARTY.txt](Tools/package/THIRD_PARTY.txt).

The night sky is made from [NASA's Deep Star Maps 2020](https://svs.gsfc.nasa.gov/4851).

<div align="right"><a href="#overgrowth-online">Back to top</a></div>
