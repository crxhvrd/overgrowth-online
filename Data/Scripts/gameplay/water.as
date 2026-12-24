// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: a character in the water of our own maps (Source/Water): wading, the current, swimming, breath, ice under the feet.
// Part of aschar.as; the levels' own water boxes (WaterIntersect there) are another thing and stay as they were

bool natural_water = false;     // in it just now
bool swimming = false;
bool on_ice = false;
float natural_level = 0.0;      // its surface, waves and all
float natural_bed = 0.0;        // how deep it is there
vec3 natural_flow;
float swim_fade = 0.0;          // 0 .. 1 since it began
float swim_stroke = 0.0;
float swim_rest = 0.0;          // until it may begin again
float natural_sound_time = 0.0;
float water_washes = 0.0;

const bool kSwimming = false;   // off till it is good enough to be a part of the game (user, 12-23): who gets in too deep sinks, and drowns
const float kSwimFloats = 1.12; // how deep the feet of a swimmer are, metres (for one of the usual size)
const float kSwimBegins = 1.22;
const float kSwimEnds = 1.02;

void LeaveNaturalWater() {
    if(natural_water) {
        natural_water = false;
        water_depth = 0.0;
        in_water = false;
        breath = 1.0;
        breath_bars = 10;
    }

    if(swimming) {
        swimming = false;
        swim_rest = 0.4;
    }
}

bool CanSwim() {
    return kSwimming && knocked_out == _awake && state == _movement_state && tethered == _TETHERED_FREE && !ledge_info.on_ledge && !this_mo.static_char;
}

// Once an update, after the character has moved
void NaturalWater(const Timestep &in ts) {
    if(!NaturalWaterAny()) {
        on_ice = false;

        if(natural_water) {
            LeaveNaturalWater();
        }

        return;
    }

    swim_rest = max(0.0, swim_rest - ts.step());
    const float feet = this_mo.position.y - _leg_sphere_size;
    float level, bed, shore;
    vec3 flow;
    bool there = NaturalWaterAt(this_mo.position, level, bed, shore, flow);
    on_ice = false;

    if(there) {
        const float ice = NaturalWaterIceTop(this_mo.position);

        if(ice > -9000.0 && feet > ice - 0.35) {
            on_ice = on_ground;
            there = false;
        }
    }

    if(there && (feet > level || feet < level - bed - 1.5)) {
        there = false;
    }

    if(!there) {
        LeaveNaturalWater();
        return;
    }

    const bool came = !natural_water;
    const float size = this_mo.rigged_object().GetCharScale();
    natural_water = true;
    natural_level = level + NaturalWaterWave(this_mo.position) * min(1.0, bed * 0.5);
    natural_bed = bed;
    natural_flow = flow;
    const float depth = level - feet;
    const float penetration = _leg_sphere_size - depth;
    water_depth = depth;
    in_water = penetration < -0.8;
    const float speed = length(this_mo.velocity);
    const float in_it = min(1.0, max(0.0, (depth - 0.15) / 1.0));

    if(state != _ragdoll_state) {
        if(!swimming) {
            // (the water holds back whoever wades, and takes along whom it reaches the hips of)
            const float slows = pow(mix(1.0, 0.9, in_it), ts.frames());
            this_mo.velocity.x *= slows;
            this_mo.velocity.z *= slows;
            this_mo.velocity += flow * (in_it * 2.6 * ts.step());
            jump_info.jetpack_fuel = min(jump_info.jetpack_fuel, p_jump_fuel * (1.0 - in_it));

            if(!on_ground && depth > 0.35) {
                // (it breaks a fall, and carries a part of the weight)
                const float deep = min(1.0, depth);

                if(this_mo.velocity.y < 0.0) {
                    this_mo.velocity.y *= pow(mix(1.0, 0.84, deep), ts.frames());
                }

                this_mo.velocity.y += (kSwimming ? 7.5 : 2.0) * deep * ts.step();
            }
        }

        if(!swimming && swim_rest <= 0.0 && depth > (on_ground ? kSwimBegins : 0.55) * size && bed > kSwimBegins * size && CanSwim()) {
            swimming = true;
            swim_fade = 0.0;
            swim_stroke = 0.0;
            flip_info.EndFlip();
            pre_jump = false;
            SetOnGround(false);
        }
    }

    if(swimming) {
        air_time = 0.0;

        if(!CanSwim()) {
            swimming = false;
        } else if(bed < kSwimEnds * size || depth < 0.3 * size) {
            swimming = false;
            swim_rest = 0.3;

            if(bed < (kSwimEnds + 0.1) * size) {
                SetOnGround(true);
                ApplyIdle(5.0, false);
            }
        }
    }

    // The sounds of it
    if(came && speed > 3.0 && depth > 0.0 && (!on_ground || state == _ragdoll_state)) {
        if(last_big_splash_time < the_time - 0.5) {
            last_big_splash_time = the_time;
            this_mo.PlaySoundGroupAttached("Data/Sounds/water_foley/bodyfall_water.xml", this_mo.position);
            AISound(this_mo.position, LOUD_SOUND_RADIUS, _sound_type_loud_foley);
            NaturalWaterSplash(vec3(this_mo.position.x, level, this_mo.position.z), this_mo.velocity, min(1.6, speed * 0.13));
        }
    } else if(speed > 0.8 && depth > 0.25 && natural_sound_time < the_time) {
        if(swimming) {
            natural_sound_time = the_time + 0.75;
            this_mo.PlaySoundGroupAttached("Data/Sounds/water_foley/wading_through_water.xml", this_mo.position);
        } else if(state == _movement_state && on_ground) {
            natural_sound_time = the_time + 0.42 / (1.0 + speed * 0.08);
            this_mo.PlaySoundGroupAttached(depth > 0.7 ? "Data/Sounds/water_foley/wading_through_water.xml" : "Data/Sounds/water_foley/steps_water.xml", this_mo.position);
        }
    }

    // Breath
    RiggedObject@ rigged_object = this_mo.rigged_object();
    Skeleton@ skeleton = rigged_object.skeleton();
    const int head_bone = skeleton.IKBoneStart("head");
    BoneTransform head_transform = BoneTransform(rigged_object.GetDisplayBoneMatrix(head_bone));
    const vec3 head_pos = head_transform * skeleton.GetPointPos(skeleton.GetBonePoint(head_bone, 0));
    // (the bones of somebody nobody sees stay where they were: never higher than he is tall)
    const float head_over = min(head_pos.y, feet + 1.75 * size) - natural_level;

    if(head_over < -0.05 && !swimming && !dialogue_control && !EditorModeActive()) {
        breath -= ts.step();

        if(breath < 0.0) {
            --breath_bars;
            breath += 1.0;
        }

        if(knocked_out != _dead && breath_bars <= 0) {
            zone_killed = 1;
            ko_shield = 0;
            TakeDamage(1.0f);
            Ragdoll(_RGDL_FALL);
            death_hint = _hint_cant_swim;
        }
    } else {
        breath = 1.0;
        breath_bars = 10;
    }

    if(depth > 0.6) {
        SetOnFire(false);
        water_washes += ts.step();

        if(water_washes > 4.0) {
            water_washes = -20.0;
            this_mo.rigged_object().CleanBlood();
        }
    } else {
        water_washes = min(0.0, water_washes);
    }
}

// Where he wants to go: somebody the computer moves makes for the bank
vec3 SwimTarget() {
    vec3 target = GetTargetVelocity();

    if(!this_mo.controlled) {
        const vec3 bank = NaturalWaterShore(this_mo.position);

        if(length_squared(bank) > 0.1) {
            target = bank;
        }
    }

    target.y = 0.0;
    const float len = length(target);
    return len > 1.0 ? target / len : target;
}

// Somebody the computer moves doesn't walk into water he can't stand in: along it, till he is round it
vec3 KeepFromDeep(const vec3 &in target) {
    if(swimming || !on_ground || !NaturalWaterAny() || (length_squared(target) < 0.01 && !(natural_water && water_depth > 1.0))) {
        return target;
    }

    if(natural_water && water_depth > 1.0) {
        // (in it already: out, before the breath ends)
        const vec3 out_of_it = NaturalWaterShore(this_mo.position);

        if(length_squared(out_of_it) > 0.1) {
            return out_of_it;
        }
    }

    float level, bed, shore;
    vec3 flow;
    const vec3 way = normalize(vec3(target.x, 0.0, target.z));

    if(!NaturalWaterAt(this_mo.position + way * 1.6, level, bed, shore, flow) || bed < 1.0 || NaturalWaterIceTop(this_mo.position + way * 1.6) > -9000.0) {
        return target;
    }

    const vec3 bank = NaturalWaterShore(this_mo.position + way * 1.6);

    if(length_squared(bank) < 0.1) {
        return target;
    }

    vec3 along = target - bank * min(0.0, dot(target, bank));
    along += bank * 0.15;
    along.y = target.y;
    return along;
}

// The eye stays over the surface, but for his own under it
vec3 CameraOverWater(const vec3 &in eye) {
    float level, bed, shore;
    vec3 flow;

    if(!natural_water || !NaturalWaterAt(eye, level, bed, shore, flow)) {
        return eye;
    }

    return vec3(eye.x, max(eye.y, level + 0.28), eye.z);
}

// In place of the controls on the ground and in the air
void SwimControls(const Timestep &in ts) {
    swim_fade = min(1.0, swim_fade + ts.step() * 2.0);
    const vec3 target = SwimTarget();
    const float size = this_mo.rigged_object().GetCharScale();
    // (stroke by stroke)
    swim_stroke += ts.step() * (0.55 + 0.45 * length(target));
    const float pull = 0.75 + 0.5 * max(0.0, sin(swim_stroke * 6.2832));
    const vec3 to = target * (2.0 * size * pull) + natural_flow;
    const float k = 1.0 - pow(0.965, ts.frames());
    this_mo.velocity.x += (to.x - this_mo.velocity.x) * k;
    this_mo.velocity.z += (to.z - this_mo.velocity.z) * k;
    // up to where he floats
    const float floats = natural_level + _leg_sphere_size - kSwimFloats * size + 0.025 * sin(swim_stroke * 6.2832);
    this_mo.velocity.y += ((floats - this_mo.position.y) * 26.0 - this_mo.velocity.y * 6.0) * ts.step();

    if(length_squared(target) > 0.01) {
        this_mo.SetRotationFromFacing(InterpDirections(this_mo.GetFacing(), normalize(target), 1.0 - pow(0.95, ts.frames())));
    }

    target_tilt = target * (24.0 * swim_fade);
    accel_tilt = vec3(0.0);
    target_duck_amount = 0.0;
    feet_moving = false;
}

void SwimAnimation(const Timestep &in ts) {
    const float speed = length(vec3(this_mo.velocity.x - natural_flow.x, 0.0, this_mo.velocity.z - natural_flow.z));
    int8 flags = left_handed ? _ANM_MIRRORED : 0;
    this_mo.SetCharAnimation("movement", 3.0f, flags);
    // (the legs tread the water, slowly)
    this_mo.rigged_object().anim_client().SetBlendCoord("speed_coord", 1.6 + speed * 0.7);
    this_mo.rigged_object().anim_client().SetBlendCoord("ground_speed", 1.6 + speed * 0.7);
    this_mo.rigged_object().anim_client().SetBlendCoord("tall_coord", 1.0);
    this_mo.rigged_object().ik_enabled = false;
    idle_stance = false;
}

void SwimCollisions(const Timestep &in ts) {
    const vec3 before = this_mo.position;
    col.GetSlidingSphereCollision(this_mo.position, _leg_sphere_size);
    this_mo.position = sphere_col.adjusted_position;
    const vec3 moved = this_mo.position - before;
    const float len = length(moved);

    if(len > 0.0001) {
        const vec3 out_way = moved / len;
        const float into = dot(this_mo.velocity, out_way);

        if(into < 0.0) {
            this_mo.velocity -= out_way * into;
        }
    }

    last_col_pos = this_mo.position;
}
