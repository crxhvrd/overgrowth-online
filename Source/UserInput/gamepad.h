// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.

// What a controller gives back: vibration, the triggers' resistance (DualSense) or buzz (Xbox), the light bar,
// and its buttons as icons (Data/Fonts/gamepad.ttf, drawn in any text: font_renderer.cpp).
#pragma once

#include <UserInput/keyTranslator.h>

#include <SDL_gamecontroller.h>

#include <cstdint>
#include <string>
#include <vector>

class Config;

namespace Gamepad {

enum Kind { kNone = 0,
            kXbox = 1,
            kPlayStation = 2 };

enum TriggerMode { kFree = 0,
                   kStiff = 1,   // harder from start on
                   kClick = 2,   // a point to pull through, between start and end
                   kShake = 3 };  // shakes from start on

struct Trigger {
    int mode = kFree;
    float start = 0.0f, end = 1.0f;  // of the way
    float force = 0.0f;              // 0 to 1
    float hertz = 0.0f;
    uint32_t until = 0;
};

struct Buzz {
    float low, high, left, right;
    uint32_t begin, until;
};

struct Pad {
    SDL_GameController* controller = nullptr;
    Kind kind = kXbox;
    bool dualsense = false;
    bool trigger_motors = false;
    bool light = false;
    std::vector<Buzz> buzzes;
    uint16_t sent[4] = {0, 0, 0, 0};
    uint32_t sent_at[2] = {0, 0};
    Trigger triggers[2];
    uint8_t sent_effect[22] = {0};
    float color[3] = {-1.0f, 0.0f, 0.0f};
    int sent_color = -1;
};

void Hints();  // before SDL starts its joysticks
void ReadConfig(Config& config);
void Open(Pad& pad, SDL_GameController* controller, int device_index);
void Close(Pad& pad);
void Update(bool in_focus);  // every step

// player: whose controller(s)
void Vibrate(int player, float low, float high, float seconds);
void VibrateTriggers(int player, float left, float right, float seconds);
void SetTrigger(int player, int side, int mode, float start, float end, float force, float hertz);  // for a moment: asked for again and again
void SetLight(int player, float r, float g, float b);

Kind KindOf(int player);                                    // the buttons' look: the setting, or the controller itself
std::string Icon(ControllerInput::Input input, Kind kind);  // "" if it has none
bool IsIcon(uint32_t codepoint);

}  // namespace Gamepad
