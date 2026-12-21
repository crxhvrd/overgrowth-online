# Overgrowth Online

Overgrowth Online is an unofficial, community-made continuation of [Overgrowth], built on the open-source engine Wolfire Games released. It brings the game online and keeps developing the engine and the game further.

It is in active development.

Only code is here. The game's data (art, levels, sounds) comes from your own copy of Overgrowth, which you can buy from [Wolfire Games].

Overgrowth Online is not affiliated with or endorsed by Wolfire Games.

## What's in it

- **Online play:** host a camp, gather your friends in it, and leave together for story co-op, arena matches or building a level.
- **Generated maps:** a new arena for every match, and landscapes of nine kinds to explore, alone or online.
- **The Insane difficulty:** a fourth difficulty with a new AI.
- **Cheats and weather** in the pause menu, and a **HUD** and **camera** with their own settings pages. All of them work offline too.
- **A rebuilt renderer** on OpenGL 4.6 and Vulkan 1.3, with DLSS, FSR and ray tracing on Vulkan, that spreads its work over all processor cores.

## Playing online

Multiplayer in the main menu has three choices: host a camp, join a game (public games, Steam friends or direct IP) and your character. It also lists the friends who are playing.

### The camp

A camp is a small level where everyone gathers as their own character. The host picks the next game on a card, sets its rules, and starts it when the players are ready. Afterwards everyone returns to the camp, with the results on its board.

- **Who may join:** public, friends or invite only, with an optional password, "Ask to join", and spectators.
- **The host can** kick, ban, or hand the camp over to another player with "Make host". Anyone can mute a player for themselves.
- **Presets** save a whole card of rules to use again.

### Story co-op

Play the campaigns' levels together, at a difficulty the host picks. Players who go down can be revived by their teammates. Everyone plays as their own character, or as the hero the level was made for.

### Arena

- **Sides:** free for all, two to four sides, or a duel ladder, where the winner stays and the others queue and watch.
- **Teams wear their colour:** dyed clothes and a soft edge light, so friend and foe can be told apart without the HUD. The host can turn it down or off.
- **Match:** first to a number of points, a number of rounds, or minutes.
- **Bots** fill the match up to the number of fighters you choose, at any difficulty up to Insane.
- **Weapons:** 31 to choose from. One for everybody, random, random but all alike, one in the middle, those on the map, or none. Shields and a randomizer are optional.
- **A fair start:** opponents start out of throwing range where the arena has the room, and nothing can be thrown in the first 2 seconds.

## Generated maps

Pick them in the camp, when you choose the next expedition. A map is made in a few seconds and is gone after it has been played: the next one is new.

- **Generated arena:** an abandoned field in a dense forest, with old fences and plots. The outline, the light and the forest change, and so does what stands in the middle: a farmhouse without its roof, a great old tree, a ruin, a dry pond or a giant fallen trunk. Every map is checked before anyone sees it: every start reaches the middle and the other starts.
- **Generated landscape:** about a square kilometre of land, made to be walked. There are nine kinds: river valley, lake, rolling woods, lone mountain, dry canyons, long ridge, joined valleys, fen and sea coast. Each gets its own kind of wood, season, hour and sky. There are no enemies or goals in it yet.
- **Online,** the host sends only the recipe. Every player's game makes the same map from it and compares the result; if one comes out different, the host sends it the files.

## The Insane difficulty

Casual, Hardcore and Expert keep the original AI. Insane uses a new one, tuned in Settings > Insane AI, where each of its habits can be switched off. Among other things it:

- jumps, kicks and strikes when it works out that the blow will land before yours;
- keeps count of its own and your health and guard, and retreats to heal when it has to;
- picks up weapons it sees, and fights differently with and against blades;
- looks at every enemy around it before it rolls, dodges or gets up;
- works as a team when it outnumbers you: one holds your attention, one goes behind you, one cuts off your way out.

Enemies are not all equally good: each gets its own skill when it appears, from beginner to flawless. "Skill differences" in the same settings narrows that down or turns it off.

It doesn't read your inputs. "Learn what you do next", which makes it remember your habits during a fight, is experimental and off by default.

## Cheats and weather

Cheats and Weather are in the pause menu. They include god mode, healing, teleporting, spawning fighters, rain, snow and the time of day. Online, the host decides who may use cheats, and the weather is the same for everyone.

## Rendering compared to the original game

The renderer is being rebuilt under the original look. Every step is checked against screenshots of the build before it; the look changes in the table are deliberate.

| | Original Overgrowth | Overgrowth Online |
|---|---|---|
| Graphics API | OpenGL 3.2 | OpenGL 4.6, or Vulkan 1.3 (Settings > Screen > Renderer). If Vulkan fails to start, the game goes back to OpenGL |
| Platforms | Windows, macOS, Linux | Windows |
| Graphics resources | One shared vertex array, filtering stored on each texture, hundreds of loose uniforms looked up by name | Direct state access, immutable textures, sampler objects, vertex layouts, uniform blocks with fixed bindings, per-frame data in one ring buffer |
| Shaders | GLSL compiled by the driver; a variant missed at load time compiled during play | The same GLSL, also built to SPIR-V. On Vulkan the game's shaders ship precompiled, mods' shaders compile once and are cached, and pipelines are prepared during the menus and at level load. Compiled shaders are kept between launches |
| Character skinning | On the CPU. The optional GPU path was slow on NVIDIA GPUs in big battles (10-12 ms a frame with 96 characters on an RTX 5070 Ti) | On the GPU, the bones read from a buffer filled each frame |
| Depth buffer | 24-bit | Reversed-Z with 32-bit float depth: more precision in the distance |
| What is drawn | Every object checked one by one on one processor core | Found by areas of the map on all cores, and shared by the depth, colour and shadow passes |
| Processor cores | Almost everything on one core | Grass, draw lists, the ray-tracing scene, lights and decals, physics positions, particles, faces, the AI's path searches and sight checks, and online snapshots are prepared on all cores |
| Materials | Colour and normal maps with a fixed shine per shader | The same on the game's levels; physically based (roughness, metalness, occlusion) on generated maps, and for any mod that asks for it. Height maps give parallax, with the sun shadowing the bumps |
| Anti-aliasing | MSAA (2x to 8x) | MSAA, or TAA on either renderer, with a sharpness slider. Characters and items write their own motion vectors; the rest of the scene is reprojected from the camera |
| Upscaling | None | On Vulkan: NVIDIA DLSS on GeForce RTX GPUs and AMD FSR 3.1 on any GPU, at native resolution as anti-aliasing (DLAA, FSR Native AA) or in Quality, Balanced, Performance and Ultra Performance modes. They use the same motion vectors as TAA |
| Ray tracing | None | On Vulkan, on graphics cards that support it: sun shadows, lamp and fire shadows, ambient occlusion, reflections and global illumination, each with its own switch. Denoised by NVIDIA NRD, DLSS Ray Reconstruction or a built-in denoiser |
| Bloom | Per colour channel: sunsets and backlit ears glowed pure red | Keeps each pixel's colour |
| Noise (dithering, grain) | A sine-based hash that comes out differently on each GPU and driver | An integer hash (PCG2D): the same on every GPU, on OpenGL and Vulkan |
| Errors | OpenGL errors hidden in release builds (an unused display list built for every item) | None on the test levels, checked with an OpenGL debug context and the Vulkan validation layer |

Next: GPU culling with multi-draw indirect and compute particles, then Intel XeSS.

## Compared to Wolfire's multiplayer prototype

Wolfire's online prototype (2021) was left unfinished. Overgrowth Online started from it and reworked it:

| | Wolfire's prototype | Overgrowth Online |
|---|---|---|
| Your character | Runs on the host: every move waits for the network | Runs on your machine: the network adds no input lag |
| Other characters | Full poses about 120 times a second, about 5 Mbit/s per player | Compact streams, about 35 kbit/s per player in a two-player game, smooth on any ping |
| Guests' frame rate | About half the host's: every streamed character's morph targets were looked up per vertex, twice a frame | Close to the host's |
| Hits | Decided on the host | Decided by the defender's own machine |
| Joining | Steam invites, or TCP by IP | Steam friends, a server browser, direct IP |
| Weapons | Pick-ups not shared | Held, thrown, stuck in a body or left on the ground: the same on every machine, tested with guests on different pings |
| Sounds | No footsteps from other players | Shared |
| Game modes | Any level, without co-op or PvP rules | Story co-op, arena PvP with bots, building levels together |
| Who may change what | Any connected player could delete, spawn or move any object and rewrite player states and settings | The host checks every message: a player can only affect their own character; hits and grabs must be in reach |
| Malformed packets | Could crash the game | Dropped unread; tested with forged attacks |

## Build a level

Several people can build one level together, live. In a camp, the host picks Build a level as the next game: an empty level, the camp itself, your saved levels and autosaves, mods' levels or the campaigns' levels. Once it starts, the level is a build session. Friends join the usual way: Steam friends, the server browser or direct IP. Each player who is allowed to build opens their own editor with F1 and goes back to play with F1. The game keeps running for everyone meanwhile. A line at the top of the screen says what F1 and Ctrl+S do and whether time is running.

The host controls the session from the Build session panel in the editor (top right), or from Windows > Multiplayer settings:

- **Freeze time** pauses the game for everyone.
- **Restart the level** restarts it for everyone, after rebuilding the AI's paths.
- **Rebuild the AI's paths** appears once edits have made them out of date.
- **Players who join may build** and a box per player decide who may use the editor.
- **Builders may save** lets builders save with Ctrl+S.
- **Edit lines in the chat** posts lines like "Bob placed 3 objects and changed 1 object".

In any other online session, the host can turn building on with "Building in this session".

### What you can do

- **Edit with every editor tool:** place, move, rotate and scale objects, copy and paste, delete, group and ungroup, use prefabs, change object properties, colours, script parameters and connections, decals, lights and hotspots, including modded objects. Anything an object saves in its parameters goes to everyone.
- **Change the sky and the level's settings.** These are sent after an editor operation, or at once while time is frozen.
- **See the other builders:** each one's camera appears as a named marker in their own colour, and what they have selected is outlined.
- **Watch drags live:** other builders see your objects move while you drag them, and the final position arrives when you let go.
- **Undo and redo** (Ctrl+Z, Ctrl+Y) your own edits. Everyone has their own history.
- **Join a session already under way:** you load the level, then receive every edit made since it was loaded or last saved.
- **Rely on autosaves:** while a build session is on, the host saves a copy every 5 minutes if anything changed. It goes to `Data/Levels/autosave/<level>_autosave.xml` in the host's write folder, and the level's own file is left alone. The editor shows when the level was last saved and whether there are unsaved changes.
- **Get fresh reflections and AI paths:** reflection captures re-render on every machine shortly after edits stop. The host rebuilds the AI's paths when the level restarts and saves them with the level.

### What you can't do (yet)

- **Edit an object someone else has selected.** The first player to select an object holds it until they deselect it. Others' changes to it are put back, with a message saying why.
- **Move players' characters.** A player's character isn't part of the level, so a builder can't move someone else's character. Moving your own isn't saved into the level either.
- **Save unless allowed.** Only the host's copy of the level is saved. Without "Builders may save", a builder's Ctrl+S asks the host, who gets a Save / Not now prompt.
- **Use files only you have.** Builders can only place what every machine has: the stock game and the mods everyone has enabled. New models, textures or sounds aren't sent. The one exception is the level file itself: a level from the host's write folder is sent to the guests.
- **Edit things that move by themselves without selecting them.** While time runs, characters, items and hotspots count as edits only while you hold them (selected) and use an editor tool on them. Otherwise their movement is the game's, and nothing is sent. Freeze time to rearrange a level that is in motion.
- **Keep a hotspot's running state.** An edited object is recreated from its saved description on every machine, so a hotspot's script state that isn't stored in its parameters restarts. Data a mod keeps outside the level, such as in the save file, isn't synced. A mod can sync that data itself through the [script API](Docs/Markdown/Overgrowth%20Online%20Script%20API.md): `Online_Send`, `Online_SendToHost` or `Online_SendToPlayer` to send, `Online_Listen` to receive, and the `online:joined` event to bring new players up to date.

## Mods

Other mods are not guaranteed to work online and have not been tested.

- The Multiplayer menu opens only when every enabled mod declares online support (`<SupportsOnline>true</SupportsOnline>` in its `mod.xml`). Most Workshop mods don't, so they have to be disabled to play online. The declaration is the mod author's own claim; nothing checks it.
- Everyone in a game needs the same mods enabled. Only the mod names are compared, not their versions: different versions of the same mod can still join each other and fall out of sync.
- Mods that only add assets (characters, weapons, maps, textures) are the most likely to work. Mods that replace the character scripts (`aschar.as`, `enemycontrol.as`) break online play: the network code relies on hooks in those scripts.
- The Overhaul mod is no longer needed: its AI, HUD, camera, weather and cheats are part of the game, and Large Battles is gone. An old copy of the mod is ignored, and the installer removes it.

## License

Based on [Overgrowth's source code](https://github.com/WolfireGames/overgrowth). Unless otherwise noted, the code is licensed under `Apache-2.0`; see [LICENSE]. Third-party libraries keep their own licenses.

[Overgrowth]: https://overgrowth.wolfire.com
[Wolfire Games]: https://wolfire.com
[LICENSE]: LICENSE
