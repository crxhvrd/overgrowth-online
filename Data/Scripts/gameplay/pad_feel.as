// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.

// What a fight feels like in the hands: included by aschar.as, run once an update for the player's own character.
// Blows shake the controller (hard and low when you take them, short and sharp when you land them), the triggers
// give the weapon's weight and the grip's strain, the light bar glows with your health. The engine's side:
// Source/UserInput/gamepad.h; a trigger let alone for 0.3 s goes free by itself (menus, the end of a level).

const int kTriggerFree = 0;
const int kTriggerStiff = 1;
const int kTriggerClick = 2;
const int kTriggerShake = 3;

float pad_shake = 0.0f;       // camera_shake as we left it
float pad_health = 3.0f;
int pad_shield = 0;
float pad_fall = 0.0f;
bool pad_ground = true;
bool pad_ledge = false;
int pad_awake = _awake;
int pad_weapon = -1;

void PadFeel() {
    int id = this_mo.controller_id;
    float health = temp_health + permanent_health + blood_health;
    float shake = camera_shake - pad_shake;
    int weapon = weapon_slots[primary_weapon_slot];

    if(UsingController() && !dialogue_control) {
        float hurt = pad_health - health + float(max(0, pad_shield - ko_shield)) * 0.5f;

        if(pad_awake == _awake && knocked_out != _awake) {
            ControllerVibrate(id, 1.0f, 0.6f, 0.9f);
            ControllerVibrateTriggers(id, 0.7f, 0.7f, 0.4f);
        } else if(hurt > 0.02f && shake > 0.3f) {
            ControllerVibrate(id, min(1.0f, 0.6f + hurt), 0.35f, 0.3f);
        } else if(shake > 0.9f) {  // (a blow stopped)
            ControllerVibrate(id, 0.35f, 0.7f, 0.2f);
            ControllerVibrateTriggers(id, 0.8f, 0.0f, 0.18f);
        } else if(shake > 0.3f) {  // (a blow landed)
            ControllerVibrate(id, weapon == -1 ? 0.4f : 0.6f, 0.55f, 0.15f);
            ControllerVibrateTriggers(id, 0.0f, 0.7f, 0.12f);
        }

        if(knocked_out == _awake) {
            if(on_ground && !pad_ground && pad_fall < -5.0f) {
                float hard = min(1.0f, (-pad_fall - 5.0f) / 12.0f);
                ControllerVibrate(id, 0.15f + 0.6f * hard, 0.1f + 0.2f * hard, 0.1f + 0.15f * hard);
            }
            if(ledge_info.on_ledge && !pad_ledge) ControllerVibrate(id, 0.25f, 0.2f, 0.09f);
            if(weapon != pad_weapon) ControllerVibrate(id, 0.0f, 0.35f, 0.08f);

            PadTriggers(id, weapon);
        }
    }

    PadLight(id);
    pad_shake = camera_shake;
    pad_health = health;
    pad_shield = ko_shield;
    if(!on_ground) pad_fall = this_mo.velocity.y;
    pad_ground = on_ground;
    pad_ledge = ledge_info.on_ledge;
    pad_awake = knocked_out;
    pad_weapon = weapon;
}

void PadTriggers(int id, int weapon) {
    // Right, the blow: a point to pull through, harder the heavier what you swing
    float weight = 0.3f;
    if(weapon != -1) {
        string label = ReadItemID(weapon).GetLabel();
        weight = label == "knife" ? 0.2f : label == "big_sword" || label == "spear" || label == "staff" ? 0.85f : 0.55f;
    }
    if(block_stunned > 0.0f) {  // (your blow was stopped: the arm doesn't answer yet)
        ControllerTrigger(id, 1, kTriggerStiff, 0.0f, 1.0f, 0.8f, 0.0f);
    } else {
        ControllerTrigger(id, 1, kTriggerClick, 0.22f, 0.45f, weight, 0.0f);
    }

    // Left, the guard and the grip: whoever you hold pulls back
    if(tethered == _TETHERED_REARCHOKE) {
        ControllerTrigger(id, 0, kTriggerShake, 0.3f, 1.0f, 0.35f, 9.0f);
    } else if(tethered != _TETHERED_FREE || ledge_info.on_ledge) {
        ControllerTrigger(id, 0, kTriggerStiff, 0.2f, 1.0f, 0.6f, 0.0f);
    } else {
        ControllerTrigger(id, 0, kTriggerStiff, 0.35f, 1.0f, 0.2f, 0.0f);
    }
}

void PadLight(int id) {
    if(knocked_out != _awake) {
        ControllerLight(id, 0.2f, 0.0f, 0.0f);
        return;
    }
    float health = max(0.0f, min(temp_health, min(permanent_health, blood_health)));
    vec3 color = mix(vec3(1.0f, 0.05f, 0.0f), vec3(0.95f, 0.65f, 0.3f), health);
    if(health < 0.35f) color *= 0.6f + 0.4f * sin(the_time * 6.0f);
    ControllerLight(id, color.x, color.y, color.z);
}
