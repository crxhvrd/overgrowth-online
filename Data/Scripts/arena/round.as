// The owner runs input and simulation. Static characters take aschar's
// idle-only path, so no locomotion, attacks, grabs or pickups. Unlike
// dialogue control, this neither heals a loser nor takes over the camera.
// A fighter just moved to its start (a jump between two frames) settles on the ground first:
// placement puts its centre on the marker, at floor height, and only the character's own
// update stands it up out of the floor; held static at once it stays half sunk, and a bot
// stays stuck in the floor after "Fight!" until a hit knocks it loose
dictionary hold_last;    // id -> its position last frame
dictionary hold_settle;  // id -> the_time until it settles, unfrozen

void HoldFighter(int id, bool hold) {
    if(id < 0 || !MovementObjectExists(id)) return;
    MovementObject@ mo = ReadCharacterID(id);
    string key = "" + id;
    vec3 last = mo.position;
    if(hold_last.exists(key)) hold_last.get(key, last);
    hold_last.set(key, mo.position);
    float settle = 0.0f;
    if(hold_settle.exists(key)) hold_settle.get(key, settle);
    if(distance(last, mo.position) > 0.5f) {
        settle = the_time + 0.5f;
        hold_settle.set(key, settle);
    }
    if(hold && Up(id) && the_time < settle) {
        mo.static_char = false;  // (falls and stands up; no walking off meanwhile)
        mo.velocity = vec3(0.0f, min(mo.velocity.y, 0.0f), 0.0f);
        return;
    }
    mo.static_char = hold && Up(id);
    if(mo.static_char) mo.velocity = vec3(0.0f);
}

// JSONValue's index operator inserts null for absent fields. Check first
// so reading a legacy or team snapshot never changes its contents.
bool LadderSnapshot() {
    return arena_state.isMember("ladder") && arena_state["ladder"].asBool();
}

// A guest knows the active slots from the translated snapshot, even when
// its own avatar didn't exist at the time of the first broadcast.
bool InRound(int id) {
    if(id < 0) return false;
    if(Online_IsHosting()) return round_fighters.find(id) >= 0;
    int at = arena_ids.find(id);
    return at >= 0 && (!LadderSnapshot() || arena_state["fighters"][at]["queue"].asInt() == 0);
}

// No weapon thrown until 2 s after "Fight!": a small arena, or a spear's 20 m, leaves no start out
// of range. Each machine for the fighters it runs, from when it saw the fight begin
const float kNoThrowTime = 2.0f;
float fight_seen = -1.0f;

void HoldThrows(int id) {
    if(id < 0 || !MovementObjectExists(id)) return;
    MovementObject@ mo = ReadCharacterID(id);
    if(mo.HasVar("no_item_throw")) mo.SetBoolVar("no_item_throw", fight_seen < 0.0f || the_time < fight_seen + kNoThrowTime);
}

void ArenaHolds() {
    int me = ArenaSelf();
    if(phase != kFighting) fight_seen = -1.0f;
    else if(fight_seen < 0.0f) fight_seen = the_time;
    HoldThrows(me);
    for(uint i = 0; i < bots.length(); ++i) HoldThrows(bots[i]);
    HoldFighter(me, phase != kFighting || !InRound(me));
    for(uint i = 0; i < bots.length(); ++i) HoldFighter(bots[i], phase != kFighting || !InRound(bots[i]));
}

// A queued avatar must not be an opponent, collision obstacle or pickup
// target either. SetEnabled is replicated by the host. Keep the player
// state so the next StartRound can admit it before placement and bot fill.
void QueueFighter(int id, bool queued) {
    Object@ actor = ReadObjectFromID(id);
    if(actor.GetEnabled() == queued) actor.SetEnabled(!queued);
}

// Keep scores in roster order. Only this line rotates. The two active
// slots are separate so a departure can't promote somebody mid-fight.
bool ladder = false;
array<int> duel_queue;
int champion = -1;
int streak = 0;

void EnterArena(int id) {
    if(roster.find(id) >= 0) return;
    roster.insertLast(id);
    points.insertLast(0);
    if(ladder) duel_queue.insertLast(id);
    snapshot_dirty = true;
}

void SeedLadder() {
    duel_queue.resize(0);
    champion = -1;
    streak = 0;
    JSON snap;
    if(!snap.parseString(Online_LobbyJson())) return;
    JSONValue here = snap.getRoot()["roster"];
    for(uint i = 0; i < here.size(); ++i) {
        if(here[i]["spectator"].asBool()) continue;
        int id = Online_GetPlayerCharacter(here[i]["id"].asInt());
        if(id >= 0 && MovementObjectExists(id)) EnterArena(id);
    }
}

void RecordDuel() {
    streak = round_winner < 0 ? 0 : round_winner == champion ? streak + 1 : 1;
    champion = round_winner;
}

// Rotate before adding any newcomers from the recap. A departed champion
// is already absent from both lists. An interrupted intro never rotates.
void RotateDuel() {
    for(uint i = 0; i < round_fighters.length(); ++i) {
        if(round_fighters[i] != champion) duel_queue.insertLast(round_fighters[i]);
    }
    round_fighters.resize(0);
    if(champion >= 0) round_fighters.insertLast(champion);
}

void NextDuel() {
    while(round_fighters.length() < 2 && duel_queue.length() > 0) {
        round_fighters.insertLast(duel_queue[0]);
        duel_queue.removeAt(0);
    }
    for(uint i = 0; i < roster.length(); ++i)
        QueueFighter(roster[i], round_fighters.find(roster[i]) < 0);
}

// One surviving fighter represents each team. An unassigned player, like
// a free-for-all fighter, is a side of one. Only a unique maximum scores.
int LeaderAtHorn(const array<int> &in up) {
    int best = 0, winner = -1;
    for(uint i = 0; i < up.length(); ++i) {
        int side = Side(up[i]);
        int count = 1;
        if(side > 0) {
            count = 0;
            bool seen = false;
            for(uint j = 0; j < up.length(); ++j) {
                if(Side(up[j]) != side) continue;
                if(j < i) seen = true;
                ++count;
            }
            if(seen) continue;
        }
        if(count > best) {
            best = count;
            winner = up[i];
        } else if(count == best) winner = -1;
    }
    return winner;
}

bool MinutesUp() {
    return match_live && ArenaRule() == "minutes" && the_time - match_start >= 60.0f * max_points;
}
