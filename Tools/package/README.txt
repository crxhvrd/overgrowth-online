OVERGROWTH ONLINE {VERSION} - PUBLIC TEST BUILD
=============================================

An unofficial, community-made continuation of Overgrowth that brings the
game online. Not affiliated with or endorsed by Wolfire Games.

This is a test build: expect bugs.

REQUIREMENTS
  Overgrowth on Steam, Windows 64-bit, Steam running. Everyone you play
  with needs this same version.

INSTALL
  1. Close Overgrowth.
  2. Run install.bat. It finds Overgrowth through Steam; if it can't:
       install.bat "D:\SteamLibrary\steamapps\common\Overgrowth"
  3. Start Overgrowth from Steam as usual.

  The installer replaces Overgrowth.exe with a small launcher and keeps
  the original as Overgrowth_stock.exe. Hold Shift while the game starts
  to get the normal game. Overgrowth Online keeps its own settings and mods
  in Documents\Wolfire\OvergrowthOnline; your normal game is not touched.

MANUAL INSTALL (if install.bat doesn't work)
  1. Close Overgrowth. Right-click the downloaded zip > Properties, tick
     Unblock, OK; then extract it.
  2. Find the game folder: in Steam, right-click Overgrowth > Manage >
     Browse local files.
  3. Copy the OvergrowthOnline folder from this package into the game
     folder (replace an older one; delete an old OverhaulOnline folder).
  4. In the game folder: if there is no Overgrowth_stock.exe yet, rename
     Overgrowth.exe to Overgrowth_stock.exe. It must stay the real game
     (about 13 MB), never the small launcher. Then copy
     launcher\Overgrowth.exe from this package into the game folder.
  5. If Documents\Wolfire\OvergrowthOnline\Data\Mods\overhaul exists (from
     a version before 0.41.59), delete it: it is part of the game now.
  6. Optional, first time only: copy your normal settings,
     Documents\Wolfire\Overgrowth\Data\config.txt, to
     Documents\Wolfire\OvergrowthOnline\Data\config.txt.
  7. Start Overgrowth from Steam.

PLAYING
  Main menu > Multiplayer. Connecting by IP needs UDP port 25744 open on
  the host, and shares your IP address with them.

THE INSANE DIFFICULTY, THE HUD, THE CAMERA, CHEATS, WEATHER
  What used to be the Overhaul mod is part of the game. Its AI is a fourth
  difficulty, Insane, tuned in Settings > Insane AI; the HUD and the camera
  have their own pages in Settings. Cheats and Weather are in the pause
  menu. Online the host decides who may cheat, and with what.

CONTROLLERS
  Xbox and PlayStation controllers work in the game and in all menus; see
  Settings > Gamepad. Start (Options) opens the menu. If a DualSense shows
  Xbox buttons, or its triggers do nothing, turn Steam Input off in
  Overgrowth's controller settings in Steam and restart the game.

VULKAN
  Settings > Screen > Renderer switches between Vulkan (the default) and
  OpenGL (restart the game after changing it). Vulkan needs a graphics
  card and driver with Vulkan 1.3. If it can't start, or the game
  dies while it starts, the game uses OpenGL for one session and then
  tries Vulkan again; after two failures in a row it stays on OpenGL. If
  0.60.0 moved you to OpenGL, choose Vulkan there again. The first time a
  level is loaded with Vulkan its shaders are compiled, which adds a few
  seconds; later loads use the saved results.

MODS
  Mods for the original game work, from the Steam Workshop or a folder.
  Maps, characters, weapons and items work online too, when everyone has
  the same ones in the same versions; the server browser shows what you
  would have to change to join. Mods with their own fighting scripts bring
  back the original fighting while they are on, and only work alone: the
  Multiplayer menu names the ones to turn off. If the game doesn't finish
  loading with mods on, the next start offers to leave them off.

UNINSTALL
  Close Overgrowth and run uninstall.bat. Steam's "Verify integrity of game
  files" also restores the original game.
  By hand: in the game folder delete Overgrowth.exe (the launcher) and
  the OvergrowthOnline folder, and rename Overgrowth_stock.exe back to
  Overgrowth.exe. Documents\Wolfire\OvergrowthOnline holds its settings and
  mods; delete it too if you don't want them. The shaders compiled for your
  PC are in %LOCALAPPDATA%\OvergrowthOnline (uninstall.bat removes them).

REPORTING BUGS
  github.com/crxhvrd/overgrowth-online/issues
  Say what happened and whether you were hosting, and attach
  Documents\Wolfire\OvergrowthOnline\logfile.txt. After a crash, also the
  newest crash_* files (.dmp and .txt) from
  Documents\Wolfire\OvergrowthOnline\crashes.
