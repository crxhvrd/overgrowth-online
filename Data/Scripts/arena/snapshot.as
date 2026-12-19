// ohl arena state 1 <seq> [#local-id ...] <json>
// Only the leading IDs go through Online::TranslateIDs. A literal "#12" in a
// name or result must survive the trip. JSON rows retain common IDs for logs.
JSONValue arena_state;
array<int> arena_ids;
int arena_seq = 0;  // level lifetime, including Continue
float round_cap = 90.0f;
float round_left = 0.0f;
float match_left = 0.0f;
bool snapshot_dirty = true;
bool requested_state = false;
int last_peer_count = -1;
dictionary arena_kos;
array<int> standing;

string ArenaRule() {
    return camp_match ? arena_card["match"].asString() : "points";
}

int ArenaSelf() {
    return Online_GetPlayerCharacter(Online_GetOwnPlayerID());
}

int ArenaKOs(int id) {
    int n = 0;
    if(arena_kos.exists("" + id)) arena_kos.get("" + id, n);
    return n;
}

// Count one elimination on the host, including bot victims and attackers.
// Do this before the last KO can move the phase to RoundOver.
void CheckStanding() {
    for(int k = int(standing.length()) - 1; k >= 0; --k) {
        int id = standing[k];
        if(Up(id)) continue;
        standing.removeAt(k);
        snapshot_dirty = true;
        if(round_fighters.find(id) < 0 || !MovementObjectExists(id)) continue;
        MovementObject@ mo = ReadCharacterID(id);
        if(!mo.HasVar("attacked_by_id")) continue;
        int attacker = mo.GetIntVar("attacked_by_id");
        if(attacker != id && round_fighters.find(attacker) >= 0)
            arena_kos.set("" + attacker, ArenaKOs(attacker) + 1);
    }
}

bool ArenaUp(int id) {
    return (!ladder || round_fighters.find(id) >= 0) && Up(id);
}

JSONValue ArenaRow(int id, int pts, bool legacy) {
    JSONValue row;
    row["id"] = JSONValue(id);
    row["name"] = JSONValue(PlayerName(id));
    row["side"] = JSONValue(Side(id));
    row["points"] = JSONValue(pts);
    row["up"] = JSONValue(ArenaUp(id));
    if(ladder) {
        row["queue"] = JSONValue(duel_queue.find(id) + 1);
        row["streak"] = JSONValue(champion == id ? streak : 0);
    }
    row["bot"] = JSONValue(legacy ? Online_GetCharacterPlayer(id) < 0 : bots.find(id) >= 0);
    row["kos"] = JSONValue(ArenaKOs(id));
    return row;
}

JSONValue RoundState() {
    JSONValue s;
    s["phase"] = JSONValue(int(phase));
    s["round"] = JSONValue(round_number);
    s["seconds"] = JSONValue(int(ceil(round_left)));
    s["clock"] = JSONValue(int(ceil(match_left)));
    s["rule"] = JSONValue(ArenaRule());
    s["limit"] = JSONValue(max_points);
    s["sides"] = JSONValue(side_count);
    s["look"] = JSONValue(camp_match ? arena_card["look"].asString() : "both");
    if(ladder) s["ladder"] = JSONValue(true);
    s["shields"] = JSONValue(kArenaShields);
    s["banner"] = JSONValue(shown_text);
    s["outcome"] = JSONValue(match_text);
    for(uint k = 0; k < roster.length(); ++k)
        s["fighters"].append(ArenaRow(roster[k], points[k], false));
    return s;
}

void ApplyState(JSONValue s, const array<int> &in ids, int seq) {
    arena_state = s;
    arena_ids = ids;
    arena_seq = seq;
    if(Online_IsClient()) {
        phase = ArenaPhase(s["phase"].asInt());
        round_number = s["round"].asInt();
        kArenaShields = s["shields"].asInt();
        ShowLocal(s["banner"].asString());
    }
    arena_dirty = true;
}

// Coalesce phase, score and banner changes at the end of the same update.
// Only rebuild JSON when a displayed second or another field changes.
void PublishState() {
    if(phase == kIntro) round_left = round_cap;
    if(ArenaRule() == "minutes" && match_live)
        match_left = max(0.0f, 60.0f * max_points - (the_time - match_start));
    int peers = GetPlayerStates().length();
    if(!snapshot_dirty && the_time < next_broadcast && peers == last_peer_count &&
       arena_state["seconds"].asInt() == int(ceil(round_left)) &&
       arena_state["clock"].asInt() == int(ceil(match_left))) {
        bool changed = false;
        for(uint k = 0; k < roster.length(); ++k)
            if(ArenaUp(roster[k]) != arena_state["fighters"][k]["up"].asBool()) changed = true;
        if(!changed) return;
    }
    last_peer_count = peers;
    snapshot_dirty = false;
    next_broadcast = the_time + 2.0f;
    JSON j;
    j.getRoot() = RoundState();
    ApplyState(j.getRoot(), roster, arena_seq + 1);
    string msg = "ohl arena state 1 " + arena_seq;
    for(uint k = 0; k < roster.length(); ++k) msg += " #" + roster[k];
    msg += " " + join(j.writeString().split("#"), "\\u0023");
    // LEVEL_TRANSIENT uses a binn string and the 512 KiB GNS transport.
    // Even eight full names and two result strings fit comfortably in 16 KiB.
    if(msg.length() < 16384) level.SendMessage(msg);
    else Log(error, "Arena snapshot too large: " + msg.length());
}

void ReceiveState(const string &in msg) {
    int start = msg.findFirst("{");
    if(start < 0) return;
    array<string> header = msg.substr(0, start - 1).split(" ");
    if(header.length() < 5 || header[3] != "1") return;
    int seq = atoi(header[4]);
    if(seq <= arena_seq) return;
    JSON j;
    if(!j.parseString(msg.substr(start))) return;
    JSONValue s = j.getRoot();
    if(s["fighters"].size() + 5 != header.length() || !s["phase"].isInt() ||
       s["phase"].asInt() < 0 || s["phase"].asInt() > int(kMatchOver)) return;
    array<int> ids;
    for(uint k = 5; k < header.length(); ++k) {
        if(header[k].length() < 2 || header[k][0] != 35) return;
        ids.insertLast(atoi(header[k].substr(1)));
    }
    ApplyState(s, ids, seq);
}
