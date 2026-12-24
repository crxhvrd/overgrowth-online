//-----------------------------------------------------------------------------
//           Name: joystick.cpp
//      Developer: Wolfire Games LLC
//    Description:
//        License: Read below
//-----------------------------------------------------------------------------
//
//   Copyright 2022 Wolfire Games LLC
//
//   Licensed under the Apache License, Version 2.0 (the "License");
//   you may not use this file except in compliance with the License.
//   You may obtain a copy of the License at
//
//       http://www.apache.org/licenses/LICENSE-2.0
//
//   Unless required by applicable law or agreed to in writing, software
//   distributed under the License is distributed on an "AS IS" BASIS,
//   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
//   See the License for the specific language governing permissions and
//   limitations under the License.
//
//-----------------------------------------------------------------------------
#include "joystick.h"

#include <Logging/logdata.h>

#include <sstream>
#include <map>
#include <algorithm>
#include <cstdlib>
#include <cmath>

Joystick::Joystick(float look_sensitivity) : look_sensitivity_(look_sensitivity),
                                             deadzone(0.1f),
                                             button_input_buffer_count(0) {
}

bool Joystick::HandleInputChange(ControllerInput::Input input, float val, uint32_t sequence_id) {
    float depth = val;
    if (input == ControllerInput::L_TRIGGER || input == ControllerInput::R_TRIGGER) {
        // (Overgrowth Online: counts as pressed, 0.5, from a third of the way; it was squared: from 71%)
        float way = std::min(1.0f, std::max(0.0f, (val / 32767.0f - 0.06f) / 0.92f));
        const float third = 0.33f;
        depth = way < third ? 0.5f * way / third : 0.5f + 0.5f * (way - third) / (1.0f - third) + 0.001f * way;
    }

    bool ret_val = false;
    if (depth > 0.0f) {
        AddInputBufferItem(input, depth, sequence_id);
        ret_val = true;
    }
    Apply(input, depth);
    return ret_val;
}

bool Joystick::HandleStick(ControllerInput::Input axis, float val, uint32_t sequence_id) {
    using namespace ControllerInput;
    int stick = axis == R_STICK_X || axis == R_STICK_Y ? 2 : 0;
    bool vertical = axis == L_STICK_Y || axis == R_STICK_Y;
    stick_[stick + (vertical ? 1 : 0)] = std::max(-1.0f, val / 32767.0f);
    float x = stick_[stick], y = stick_[stick + 1];
    float length = std::sqrt(x * x + y * y);
    float zone = std::min(0.95f, std::max(0.0f, deadzone));
    float scale = 0.0f;
    if (length > zone) {
        float way = std::min(1.0f, (length - zone) / (0.98f - zone));  // (many sticks never quite reach 1)
        scale = way * way / length;
    }
    x *= scale;
    y *= scale;
    const Input inputs[2][4] = {{L_STICK_XN, L_STICK_XP, L_STICK_YN, L_STICK_YP}, {R_STICK_XN, R_STICK_XP, R_STICK_YN, R_STICK_YP}};
    const float depths[4] = {-x, x, -y, y};
    bool moved = false;
    for (int i = 0; i < 4; ++i) {
        float depth = std::min(1.0f, std::max(0.0f, depths[i]));
        Apply(inputs[stick / 2][i], depth);
        if (depth > 0.0f && (i >= 2) == vertical) {
            AddInputBufferItem(inputs[stick / 2][i], depth, sequence_id);
            moved = true;
        }
    }
    return moved;
}

void Joystick::Apply(ControllerInput::Input input, float depth) {
    std::pair<BindingMap::iterator, BindingMap::iterator> range = binding_.equal_range(input);
    for (BindingMap::iterator iter = range.first; iter != range.second; ++iter) {
        SetButtonDown(iter->second, depth);
    }
}

void Joystick::ProcessBinding(ControllerInput::Input input, const std::string command) {
    binding_.insert(std::pair<ControllerInput::Input, std::string>(input, command));
}

float Joystick::GetButtonDown(const std::string &name) const {
    ButtonMap::const_iterator iter(buttons_down_.find(name));
    if (iter != buttons_down_.end()) {
        return iter->second;
    } else {
        return false;
    }
}

void Joystick::SetButtonDown(const std::string &name, float depth) {
    ButtonMap::iterator iter(buttons_down_.find(name));
    if (iter != buttons_down_.end()) {
        iter->second = depth;
    } else {
        buttons_down_.insert(std::pair<std::string, float>(name, depth));
    }
}

void Joystick::ClearBinding() {
    binding_.clear();
}

void Joystick::AddInputBufferItem(ControllerInput::Input input, float depth, uint32_t sequence_id) {
    if (button_input_buffer_count >= button_input_buffer_size) {
        for (unsigned i = 1; i < button_input_buffer_count; i++) {
            button_input_buffer[i - 1] = button_input_buffer[i];
        }
        button_input_buffer_count--;
    }

    button_input_buffer[button_input_buffer_count].s_id = sequence_id;
    button_input_buffer[button_input_buffer_count].input = input;
    button_input_buffer[button_input_buffer_count].depth = depth;
    button_input_buffer_count++;
}

std::vector<Joystick::JoystickPress> Joystick::GetJoystickInputs() {
    std::vector<Joystick::JoystickPress> presses;
    presses.resize(button_input_buffer_count);
    for (unsigned i = 0; i < button_input_buffer_count; i++) {
        presses[i] = button_input_buffer[i];
    }
    return presses;
}

const float KeyState::kDepthThreshold = 0.5f;

KeyState::KeyState()
    : count(0), depth_count(0), depth(0) {}

bool KeyState::operator!=(const KeyState &other) const {
    return count != other.count || depth != other.depth || depth != other.depth_count;
}

PlayerInput::PlayerInput() : enabled(true),
                             remote_controlled(false) {}
