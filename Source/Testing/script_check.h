// Copyright (c) 2026 crxhvrd
// SPDX-License-Identifier: GPL-3.0-only
// GNU GPL version 3 with additional permissions: see LICENSES/README.md
#pragma once

#include <string>

// Compiles scripts against the functions the game gives them, without a window or the GPU:
//   OvergrowthOnline.exe --check-scripts "level.as,mainmenu.as" --write-dir <folder> --game-data <the game>
// level*.as as a level's script, anything else as a menu's. How many didn't compile; the reasons on stdout.
//
// With --draw-menus <file>: its lines "name|script.as|code" run the code in that script (it builds a menu),
// and what the menu would draw is written to <file>.<name>.json (IMUIPaper; Tools/draw_menus.py paints it).
int CheckScripts(const std::string& names, const std::string& draw, const char* program, const char* write_dir, const char* working_dir);
