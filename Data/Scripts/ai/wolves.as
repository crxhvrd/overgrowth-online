//-----------------------------------------------------------------------------
//           Name: ai/wolves.as
//    Description: The Insane AI against a wolf (user 12-22). Included by enemycontrol.as.
//                 What the body does with a blow at a wolf (aschar.as PrepareToBlock,
//                 HitByAttack, HitByItem), unless the striker is a wolf too:
//                 - a punch, a kick from the ground, a staff: blocked, always, even lying down
//                 - a thrown weapon: startles it, no more
//                 - the leg cannon: goes through, puts it on the ground, costs it a shield
//                 - a blade: goes through; it costs a shield, and with none left it kills.
//                   Into a wolf that is down or in the air it goes with its full damage
//                 Its own blows can't be blocked, only dodged (then it stands stunned for a
//                 second), and one is enough; it runs half as fast again as we do.
//                 So: no blow from the ground without a blade; kick it as it comes, as it
//                 recovers, while it is after another; a blade for when it is down or open;
//                 fetch one while it can't reach us. Fear of wolves is for other difficulties
//-----------------------------------------------------------------------------

bool aio_wolves = false;            // Settings > Insane AI "Know wolves"
bool aio_wolf_now = false;          // the one we fight is a wolf: a dog kicks too (AIOCanJumpKick)
int aio_wolf_blow_id = -1;          // decided once for each of its blows
float aio_wolf_blow_until = 0.0f;
float aio_wolf_next = 0.0f;

bool AIOWolfFoe(MovementObject@ t) {
    return aio_on && aio_wolves && species != _wolf && t.GetIntVar("species") == _wolf && !this_mo.OnSameTeam(t) &&
        t.rigged_object().GetRelativeCharScale() > 0.8f;
}

bool AIOSharpLabel(const string &in label) {
    return label == "knife" || label == "sword" || label == "rapier" || label == "big_sword" || label == "spear";
}

bool AIOHoldsSharp() {
    int weap = weapon_slots[primary_weapon_slot];
    return ItemExists(weap) && AIOSharpLabel(ReadItemID(weap).GetLabel());
}

// Seconds until its blow at anybody (-1: it isn't swinging, or past it)
float AIOWolfBlow(MovementObject@ t) {
    return t.GetIntVar("state") == _attack_state ? t.rigged_object().anim_client().GetTimeUntilEvent("attackimpact") : -1.0f;
}

// It can't answer now: down, past its blow, stunned by a dodge, after somebody else, its back to us
bool AIOWolfOpen(MovementObject@ t) {
    int t_state = t.GetIntVar("state");

    if(t_state == _ragdoll_state || t_state == _hit_reaction_state || t.GetFloatVar("block_stunned") > 0.2f) {
        return true;
    }

    if(t_state == _attack_state) {
        return AIOWolfBlow(t) < 0.0f || t.GetIntVar("target_id") != this_mo.GetID();
    }

    return AIOBackTurned(t);
}

// WantsToAttack(): is a blow from the ground worth anything?
bool AIOWolfHoldsBlow() {
    if(!aio_wolf_now || !on_ground || chase_target_id == -1 || !MovementObjectExists(chase_target_id)) {
        return false;
    }

    return !AIOHoldsSharp() || !AIOWolfOpen(ReadCharacterID(chase_target_id));
}

// Off the ground so that we are in the air when it gets here. It comes at whoever it is after and
// doesn't step aside, so what matters is when, not where (AIOLaunchJumpKickAt aims at people who
// back off). The body kicks by itself once it is near enough, 0.3 s ahead, and hits 0.2 s later
bool AIOLaunchIntoWolf(MovementObject@ t, float dist) {
    vec3 dir = AIOFlat(t.position - this_mo.position);
    dir = dist > 0.01f ? dir / dist : this_mo.GetFacing();
    float closing = max(0.0f, dot(AIOFlat(t.velocity), dir) * -1.0f);
    float g = -physics.gravity_vector.y;

    for(int i = 0; i < 4; ++i) {
        float ours = AIOMaxJumpHorz() * (1.0f - 0.25f * float(i));
        float meet = (dist - 1.3f) / (closing + ours);

        if(meet < 0.2f || meet > 0.6f) {
            continue;
        }

        vec3 vel = dir * ours + vec3(0.0f, min(AIOMaxJumpVert(), max(2.8f, g * (meet + 0.28f) * 0.5f)), 0.0f);

        if(AIOArcClear(vel, 0.0f)) {
            AIOLaunchAir(vel, "wolf_kick");
            return true;
        }
    }

    return false;
}

float aio_wolf_down_time = -10.0f;  // when it last lay on the ground

// A kick now? Straight into its charge is the best moment there is: it can't stop
bool AIOKickWolf(MovementObject@ t, float dist) {
    float reach = 6.5f + 0.35f * length(t.velocity);

    if(!AIOCanJumpKick() || !AIOCanLeaveGround() || jump_delay > 0.0f || aio_jk <= 0.0f || t.GetIntVar("state") == _ragdoll_state ||
            !t.GetBoolVar("on_ground") || abs(t.position.y - this_mo.position.y) > 1.5f || dist > reach || AIOTeammateJumpKicking(t.GetID())) {
        return false;
    }

    // (getting up: before it is on its way again)
    bool open = AIOWolfOpen(t) || time - aio_wolf_down_time < 0.8f;

    if(!open && RangedRandomFloat(0.0f, 1.0f) > mix(0.35f, 0.9f, AIODifficulty()) * mix(0.6f, 1.0f, aio_skill)) {
        return false;
    }

    if(dist < 2.4f && AIOLaunchCloseKick(t, "wolf_close_kick")) {
        return true;
    }

    return AIOClearLine(this_mo.position, t.position) && AIOLaunchIntoWolf(t, dist);
}

// In place of the usual jumps and rolls (AIOUpdateAir), every tick while we stand
void AIOFightWolf(MovementObject@ t) {
    float dist = xz_distance(this_mo.position, t.position);
    float blow = AIOWolfBlow(t);
    bool at_us = blow >= 0.0f && t.GetIntVar("target_id") == this_mo.GetID();

    if(t.GetIntVar("state") == _ragdoll_state) {
        aio_wolf_down_time = time;
    }

    if(AIOHoldsSharp() && AIOWolfOpen(t) && dist < 7.0f) {
        target_attack_range = 0.0f;  // down, or busy: this is what the blade is for
        ai_attacking = true;
        dont_attack_before = 0.0f;

        if(dist < 3.0f) {
            return;
        }
    } else {
        target_attack_range = t.GetIntVar("state") == _ragdoll_state ? 3.4f : 4.6f;
        ai_attacking = false;
    }

    // It swings at us: a roll out of it now and then, else the body's own dodge (ShouldDefend)
    if(at_us && dist < 3.6f) {
        if(blow < 0.4f && blow > 0.12f && (aio_wolf_blow_id != t.GetID() || time > aio_wolf_blow_until)) {
            aio_wolf_blow_id = t.GetID();
            aio_wolf_blow_until = time + blow + 0.3f;
            vec3 away = normalize(AIOFlat(this_mo.position - t.position));

            if(aio_rolls && AIOCanRoll() && RangedRandomFloat(0.0f, 1.0f) < (active_dodge_recharge_time > time ? 0.95f : 0.45f) * mix(0.5f, 1.0f, aio_skill)) {
                AIOStartRoll(AIOExitOr(away, 1.35f, AIORotateY(away, rand() % 2 == 0 ? 0.9f : -0.9f)), "wolf_roll");
            }
        }

        return;
    }

    if(time < aio_wolf_next) {
        return;
    }

    aio_wolf_next = time + RangedRandomFloat(0.05f, 0.14f);

    if(AIOKickWolf(t, dist)) {
        aio_wolf_next = time + 0.5f;
    }
}

// Too close with nothing to do: make room. It is faster, so only while it isn't coming
bool AIOWolfMovement(vec3 &out move) {
    if(!aio_wolf_now || chase_target_id == -1 || !MovementObjectExists(chase_target_id) || time < aio_dodge_until || !on_ground) {
        return false;
    }

    MovementObject@ t = ReadCharacterID(chase_target_id);

    if((AIOHoldsSharp() && AIOWolfOpen(t)) || xz_distance(this_mo.position, t.position) > (t.GetIntVar("state") == _ragdoll_state ? 2.8f : 4.0f)) {
        return false;
    }

    move = AIORetreatMovement();
    return true;
}

// A weapon for a wolf: anything that cuts, the longer the better; a staff is no use
float AIOWolfWeaponValue(const string &in label) {
    if(!AIOSharpLabel(label)) {
        return 0.0f;
    }

    return label == "knife" ? 1.1f : 1.3f;
}

// Is there time to fetch it? It lies down for a while after a kick; else it must be further off than its speed covers
bool AIOWolfFetchSafe(MovementObject@ wolf, float way) {
    if(wolf.GetIntVar("state") == _ragdoll_state) {
        return way < 9.0f;
    }

    if(wolf.GetIntVar("state") == _attack_state && wolf.GetIntVar("target_id") != this_mo.GetID()) {
        return way < 14.0f;  // (busy with one of us)
    }

    return xz_distance(wolf.position, this_mo.position) > way * 0.6f + 4.0f;
}
