// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
#include "gamepad.h"

#include <UserInput/input.h>
#include <Internal/config.h>
#include <Logging/logdata.h>

#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Gamepad {
namespace {

float g_vibration = 1.0f;
bool g_triggers = true;
bool g_light = true;
int g_icons = 0;  // 0: the controller's own

float Clamp01(float v) {
    return v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f;  // (a NaN is 0)
}

template <typename F>
void EachPad(int player, F f) {
    for (auto& it : Input::Instance()->GetOpenJoysticks()) {
        if (it.second->pad.controller && (player < 0 || it.second->player_input == player)) {
            f(it.second->pad);
        }
    }
}

// The DualSense's own language for a trigger: eleven bytes. It counts ten places along the way
// (0 let go, 9 pulled) and eight strengths.
void TriggerBytes(const Trigger& t, uint8_t* out) {
    memset(out, 0, 11);
    int force = std::min(7, (int)(Clamp01(t.force) * 8.0f));
    if (t.mode == kFree || t.force <= 0.0f) {
        out[0] = 0x05;
    } else if (t.mode == kClick) {
        int start = std::max(2, std::min(7, (int)(t.start * 9.0f + 0.5f)));
        int end = std::max(start + 1, std::min(8, (int)(t.end * 9.0f + 0.5f)));
        int places = (1 << start) | (1 << end);
        out[0] = 0x25;
        out[1] = (uint8_t)places;
        out[2] = (uint8_t)(places >> 8);
        out[3] = (uint8_t)force;
    } else {
        int start = std::max(0, std::min(9, (int)(t.start * 9.0f + 0.5f)));
        uint32_t places = 0, forces = 0;
        for (int i = start; i < 10; ++i) {
            places |= 1u << i;
            forces |= (uint32_t)force << (3 * i);
        }
        out[0] = t.mode == kStiff ? 0x21 : 0x26;
        out[1] = (uint8_t)places;
        out[2] = (uint8_t)(places >> 8);
        for (int i = 0; i < 4; ++i) out[3 + i] = (uint8_t)(forces >> (8 * i));
        if (t.mode == kShake) out[9] = (uint8_t)std::max(1.0f, std::min(255.0f, t.hertz));
    }
}

// The right trigger first, then the left one
void SendTriggers(Pad& pad, const uint8_t* effect) {
    if (memcmp(effect, pad.sent_effect, 22) == 0) return;
    uint8_t report[47] = {0};
    report[0] = 0x04 | 0x08;  // (the triggers; the light stays SDL's)
    if (pad.sent[0] || pad.sent[1]) {  // (a report without the motors in it stops them: as SDL sends them)
        report[0] |= 0x01 | 0x02;
        report[2] = (uint8_t)(pad.sent[1] >> 9);
        report[3] = (uint8_t)(pad.sent[0] >> 9);
    }
    memcpy(report + 10, effect, 22);
    if (SDL_GameControllerSendEffect(pad.controller, report, sizeof(report)) >= 0) {  // (0, or how many bytes went)
        memcpy(pad.sent_effect, effect, 22);
    } else {
        LOGW << "The controller's triggers can't be set: " << SDL_GetError() << std::endl;
        pad.dualsense = false;
    }
}

void FreeTriggers(Pad& pad) {
    uint8_t effect[22] = {0};
    effect[0] = effect[11] = 0x05;
    SendTriggers(pad, effect);
}

uint16_t Motor(float v) {
    return (uint16_t)(Clamp01(v * g_vibration) * 65535.0f);
}

// (sent again before its time is over: SDL stops it by itself if the game hangs)
void SendMotors(Pad& pad, int pair, float a, float b, uint32_t now) {
    uint16_t want[2] = {Motor(a), Motor(b)};
    uint16_t* sent = pad.sent + pair * 2;
    bool on = want[0] || want[1];
    bool same = std::abs(want[0] - sent[0]) < 1300 && std::abs(want[1] - sent[1]) < 1300 && on == (sent[0] || sent[1]);
    if (same && (!on || now - pad.sent_at[pair] < 150)) return;
    if (pair == 0) {
        SDL_GameControllerRumble(pad.controller, want[0], want[1], on ? 300 : 0);
    } else {
        SDL_GameControllerRumbleTriggers(pad.controller, want[0], want[1], on ? 300 : 0);
    }
    sent[0] = want[0];
    sent[1] = want[1];
    pad.sent_at[pair] = now;
}

void Add(int player, const Buzz& buzz) {
    if (g_vibration <= 0.0f) return;
    EachPad(player, [&](Pad& pad) {
        if (pad.buzzes.size() < 16) pad.buzzes.push_back(buzz);
    });
}

}  // namespace

void Hints() {
    // (over Bluetooth a DualSense only vibrates, and stiffens its triggers, in its full mode)
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS4_RUMBLE, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5_RUMBLE, "1");
}

void ReadConfig(Config& c) {
    auto number = [&](const char* key, float otherwise) {
        return c.HasKey(key) ? c.GetRef(key).toNumber<float>() : otherwise;
    };
    g_vibration = std::max(0.0f, std::min(1.5f, number("gamepad_vibration", 1.0f)));
    auto on = [&](const char* key) {
        return !c.HasKey(key) || (c.GetRef(key).str() != "false" && c.GetRef(key).str() != "0");
    };
    g_triggers = on("gamepad_triggers");
    g_light = on("gamepad_light");
    std::string icons = c.HasKey("gamepad_icons") ? c.GetRef("gamepad_icons").str() : "auto";
    g_icons = icons == "xbox" ? kXbox : icons == "playstation" ? kPlayStation : 0;
}

void Open(Pad& pad, SDL_GameController* controller, int device_index) {
    pad = Pad();
    pad.controller = controller;
    SDL_GameControllerType type = SDL_GameControllerGetType(controller);
    pad.kind = type == SDL_CONTROLLER_TYPE_PS3 || type == SDL_CONTROLLER_TYPE_PS4 || type == SDL_CONTROLLER_TYPE_PS5 ? kPlayStation : kXbox;
    pad.dualsense = type == SDL_CONTROLLER_TYPE_PS5;
    pad.trigger_motors = SDL_GameControllerHasRumbleTriggers(controller) == SDL_TRUE;
    pad.light = SDL_GameControllerHasLED(controller) == SDL_TRUE;
    LOGI << "Controller " << device_index << ": type " << (int)type << ", vendor " << SDL_GameControllerGetVendor(controller)
         << ", product " << SDL_GameControllerGetProduct(controller) << (SDL_GameControllerHasRumble(controller) ? ", vibrates" : "")
         << (pad.trigger_motors ? ", its triggers too" : "") << (pad.light ? ", has a light" : "")
         << (pad.dualsense ? ", adaptive triggers" : "") << std::endl;
}

void Close(Pad& pad) {
    if (!pad.controller) return;
    if (SDL_GameControllerGetAttached(pad.controller)) {
        SDL_GameControllerRumble(pad.controller, 0, 0, 0);
        if (pad.dualsense) FreeTriggers(pad);
    }
    SDL_GameControllerClose(pad.controller);
    pad.controller = nullptr;
}

void Update(bool in_focus) {
    uint32_t now = SDL_GetTicks();
    EachPad(-1, [&](Pad& pad) {
        float power[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        for (size_t i = 0; i < pad.buzzes.size();) {
            const Buzz& b = pad.buzzes[i];
            if (now >= b.until || !in_focus) {
                pad.buzzes.erase(pad.buzzes.begin() + i);
                continue;
            }
            // (full for the first half, then dying away)
            float left = std::min(1.0f, 2.0f * (float)(b.until - now) / (float)std::max(1u, b.until - b.begin));
            power[0] = std::max(power[0], b.low * left);
            power[1] = std::max(power[1], b.high * left);
            power[2] = std::max(power[2], b.left * left);
            power[3] = std::max(power[3], b.right * left);
            ++i;
        }
        SendMotors(pad, 0, power[0], power[1], now);
        if (pad.trigger_motors) SendMotors(pad, 1, power[2], power[3], now);

        if (pad.dualsense) {
            uint8_t effect[22];
            for (int side = 0; side < 2; ++side) {
                Trigger t = pad.triggers[side];
                if (now >= t.until || !in_focus || !g_triggers) t = Trigger();
                if (g_triggers && power[2 + side] > 0.05f) {  // (a buzz goes before what holds it)
                    t.mode = kShake;
                    t.start = 0.0f;
                    t.force = power[2 + side] * std::min(1.0f, g_vibration);
                    t.hertz = 40.0f;
                }
                TriggerBytes(t, effect + (side == 1 ? 0 : 11));
            }
            SendTriggers(pad, effect);
        }

        if (pad.light && pad.color[0] >= 0.0f) {
            int color = 0;
            for (int i = 0; i < 3; ++i) color = color << 8 | (g_light ? (int)(Clamp01(pad.color[i]) * 15.0f) * 17 : i == 2 ? 64 : 0);
            if (color != pad.sent_color) {
                SDL_GameControllerSetLED(pad.controller, (Uint8)(color >> 16), (Uint8)(color >> 8), (Uint8)color);
                pad.sent_color = color;
            }
        }
    });
}

void Vibrate(int player, float low, float high, float seconds) {
    uint32_t now = SDL_GetTicks();
    Add(player, {Clamp01(low), Clamp01(high), 0.0f, 0.0f, now, now + (uint32_t)(std::max(0.03f, std::min(5.0f, seconds)) * 1000.0f)});
}

void VibrateTriggers(int player, float left, float right, float seconds) {
    uint32_t now = SDL_GetTicks();
    Add(player, {0.0f, 0.0f, Clamp01(left), Clamp01(right), now, now + (uint32_t)(std::max(0.03f, std::min(5.0f, seconds)) * 1000.0f)});
}

void SetTrigger(int player, int side, int mode, float start, float end, float force, float hertz) {
    if (side < 0 || side > 1) return;
    Trigger t;
    t.mode = mode;
    t.start = Clamp01(start);
    t.end = Clamp01(end);
    t.force = Clamp01(force);
    t.hertz = hertz;
    t.until = SDL_GetTicks() + 300;
    EachPad(player, [&](Pad& pad) { pad.triggers[side] = t; });
}

void SetLight(int player, float r, float g, float b) {
    EachPad(player, [&](Pad& pad) {
        pad.color[0] = Clamp01(r);
        pad.color[1] = Clamp01(g);
        pad.color[2] = Clamp01(b);
    });
}

Kind KindOf(int player) {
    if (g_icons != 0) return (Kind)g_icons;
    // (of several, the one touched last)
    Kind kind = kNone;
    for (auto& it : Input::Instance()->GetOpenJoysticks()) {
        if (player >= 0 && it.second->player_input != player) continue;
        if (kind == kNone || it.first == Input::Instance()->last_joystick) kind = it.second->pad.kind;
    }
    return kind == kNone ? kXbox : kind;
}

// The font's places, U+E000 and on: Tools/make_gamepad_font.py has the same list
std::string Icon(ControllerInput::Input input, Kind kind) {
    using namespace ControllerInput;
    bool ps = kind == kPlayStation;
    int at = -1;
    switch (input) {
        case A: at = ps ? 0x04 : 0x00; break;
        case B: at = ps ? 0x05 : 0x01; break;
        case X: at = ps ? 0x06 : 0x02; break;
        case Y: at = ps ? 0x07 : 0x03; break;
        case D_UP: at = 0x08; break;
        case D_RIGHT: at = 0x09; break;
        case D_DOWN: at = 0x0A; break;
        case D_LEFT: at = 0x0B; break;
        case LB: at = ps ? 0x11 : 0x0D; break;
        case RB: at = ps ? 0x12 : 0x0E; break;
        case L_TRIGGER: at = ps ? 0x13 : 0x0F; break;
        case R_TRIGGER: at = ps ? 0x14 : 0x10; break;
        case L_STICK_PRESSED: at = 0x17; break;
        case R_STICK_PRESSED: at = 0x18; break;
        case START: at = ps ? 0x1B : 0x19; break;
        case BACK: at = ps ? 0x1C : 0x1A; break;
        case L_STICK_X:
        case L_STICK_Y: at = 0x15; break;
        case R_STICK_X:
        case R_STICK_Y: at = 0x16; break;
        case L_STICK_YN: at = 0x20; break;
        case L_STICK_XP: at = 0x21; break;
        case L_STICK_YP: at = 0x22; break;
        case L_STICK_XN: at = 0x23; break;
        case R_STICK_YN: at = 0x24; break;
        case R_STICK_XP: at = 0x25; break;
        case R_STICK_YP: at = 0x26; break;
        case R_STICK_XN: at = 0x27; break;
        default: return "";
    }
    std::string text = "\xEE\x80\x80";
    text[2] = (char)(0x80 + at);
    return text;
}

bool IsIcon(uint32_t codepoint) {
    return codepoint >= 0xE000 && codepoint < 0xE040;
}

}  // namespace Gamepad
