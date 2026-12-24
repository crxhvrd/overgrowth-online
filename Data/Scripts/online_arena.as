//-----------------------------------------------------------------------------
//           Name: online_arena.as
//    Script Type: Level
//    Description: Overgrowth Online: the arenas (Waterfall Cave, Magma Arena,
//                 Rock Cave, Stucco Courtyard), player against player. The
//                 engine runs it instead of multi_arena.as / arena_level.as
//                 when the level is played online (Level::Initialize).
//
//                 The arena's rules without its AI: a match takes one of the
//                 level's battle setups (spots, weapons, items, intro); a
//                 weapon match is a fight to the death (one point), the others
//                 are two points; the last one standing takes the round;
//                 everyone for themselves. The crowd and the arena music.
//
//                 Bots (the host's AI fighters, config "oo_arena_bots": fill the
//                 match up to that many fighters, 0 none; 2 if never set): a
//                 player who joins takes a bot's place from the next round.
//                 The randomizer (config "oo_arena_random"): every round each
//                 fighter, players and bots, becomes a random species and look
//                 with random gear; when it is switched off the players get
//                 their own characters back.
//                 Everyone has knockout shields (kArenaShields; full again at
//                 each round start).
//
//                 The host runs the matches and tells the guests:
//                   ohl arena state 1 ...                   see arena/snapshot.as
//                   ohl arena fight                          "Fight!": everyone heals
//                   ohl arena over                           the round is over
//                   ohl arena become #<char> <path>|own      the randomizer: that player's machine switches it
//                   ohl arena disarm                         empty every character's hands and sheaths (old weapons go)
//                 and places every player where it runs (Online_PlaceAvatar).
//        License: Apache-2.0 (as the Wolfire scripts it draws from)
//-----------------------------------------------------------------------------

#include "threatcheck.as"
#include "music_load.as"
#include "multi_arena/multi_arena_music.as"

MusicSegmentHandler msh;

// ---- the match (host) ----------------------------------------------------

enum ArenaPhase {
    kWaiting,    // fewer than two players
    kIntro,      // players placed, the announcements
    kFighting,
    kRoundOver,
    kMatchOver
}

ArenaPhase phase = kWaiting;
float phase_time = 0.0f;   // the_time when the phase began
int intro_step = 0;

array<int> bots;           // the host's AI fighters
int bot_serial = 0;

// The randomizer: this round's (per active place) character and gear
bool random_round = false;
bool random_last = false;    // the round before was random (off now: own characters back)
bool become_pending = false; // this round switches characters (sent as it starts)
bool place_pending = false;  // a switching round: the fighters go to their spots once switched
float arm_at = 0.5f;         // the round's weapons, this long after its start
bool clear_pending = false;  // the old weapons go once every machine emptied its characters' hands

int kArenaShields = 5;  // aschar.as "Knockout Shield": hits that don't knock you out
float next_shields = 0.0f;
array<string> rnd_paths;     // character file, "own" (the player's own), "" unchanged
array<string> rnd_hand;      // weapon in hand, "" none
array<bool> rnd_knife;       // a knife in the sheath too
array<bool> rnd_wolf;

const array<array<string>> kRndCharacters = {
    {"turner", "pale_turner", "male_rabbit_1", "male_rabbit_2", "male_rabbit_3", "female_rabbit_1", "female_rabbit_2",
     "female_rabbit_3", "raider_rabbit", "guard", "guard2", "base_guard", "heavy", "heavy2", "commander", "civ",
     "pale_rabbit_civ", "ancient", "femaleancient", "bijou", "jairo", "donatas", "reaper", "ghost"},
    {"cat", "male_cat", "female_cat", "striped_cat", "fancy_striped_cat", "cobus", "drika", "ferdi"},
    {"dog_soldier", "lt_dog_big", "lt_dog_female", "lt_dog_male_1", "lt_dog_male_2"},
    {"rat", "female_rat", "hooded_rat"},
    {"wolf", "male_wolf"}
};
// How often each of those comes up (of 100): a wolf outclasses everyone, so rarely
const array<int> kRndWeights = {30, 23, 22, 22, 3};

int RandomSpecies(bool wolf_taken) {
    int total = 0;
    for(uint i = 0; i < kRndWeights.length(); ++i) {
        total += (wolf_taken && i == 4) ? 0 : kRndWeights[i];
    }
    int r = rand() % total;
    for(uint i = 0; i < kRndWeights.length(); ++i) {
        int w = (wolf_taken && i == 4) ? 0 : kRndWeights[i];
        if(r < w) {
            return int(i);
        }
        r -= w;
    }
    return 0;
}
array<int> roster;         // the players' (and bots') characters in this match
array<int> round_fighters; // active subset, in start and gear order
array<int> points;         // their points
int max_points = 2;
bool weapons_match = false;
string intro = "";
int round_number = 0;
int round_winner = -1;

array<vec3> spots;           // where players stand at a round start, in order
array<string> spot_weapons;  // what each spot's player holds ("" nothing)
array<string> item_paths;    // the setup's weapons on the ground
array<vec3> item_spots;
vec3 arena_center;
array<int> round_items;      // weapons made for this round
bool arm_pending = false;    // the round's weapons come once the old ones are gone everywhere

float next_broadcast = 0.0f;

// Spawn markers: arena_spawn (by LocName) or character_spawn (Stucco Courtyard)
array<int> marker_ids;
array<string> marker_names;
array<int> marker_types;     // character_spawn game_type, -1 none

// ---- shown (everyone) ----------------------------------------------------

string shown_text = "";
#include "arena/hud.as"
#include "arena/weapons.as"

// The crowd: each machine from what it sees
float audience_excitement = 0.0f;
int audience_sound_handle = -1;
float crowd_cheer_amount = 0.0f;
float crowd_cheer_vel = 0.0f;

// ---- level script entry points --------------------------------------------

JSONValue arena_card;
int side_count = 0;
dictionary arena_sides;
array<int> side_points(5, 0);
float match_start = 0;
bool camp_match = false;

int Side(int id) {
    // (only when there is one: dictionary get's out value is a temporary, garbage for a
    // missing key; a player without a side got a random team: two could share one)
    if(!arena_sides.exists("" + id)) {
        return 0;
    }
    int side = 0;
    arena_sides.get("" + id, side);
    return side;
}

void ArenaSides() {
    arena_sides.deleteAll();  // (from scratch each round: leavers and old bots keep no side)
    if(side_count < 2) return;
    JSON snap;
    if(!snap.parseString(Online_LobbyJson())) return;
    JSONValue here = snap.getRoot()["roster"];
    array<int> counts(side_count + 1, 0);
    for(uint i = 0; i < here.size(); ++i) {
        int id = Online_GetPlayerCharacter(here[i]["id"].asInt());
        int side = here[i]["team"].asInt();
        if(id < 0 || side < 1 || side > side_count) continue;
        arena_sides.set("" + id, side);
        counts[side]++;
    }
    for(uint k = 0; k < bots.length(); ++k) {
        int least = 1;
        for(int i = 2; i <= side_count; ++i) if(counts[i] < counts[least]) least = i;
        arena_sides.set("" + bots[k], least);
        counts[least]++;
    }
    for(uint k = 0; k < roster.length(); ++k) {
        OwnTeam(roster[k]);
        points[k] = side_points[Side(roster[k])];
    }
}

// The players the camp sent (not spectators): who the first round waits for
int CampFighters() {
    JSON snap;
    if(!snap.parseString(Online_LobbyJson())) return 0;
    JSONValue here = snap.getRoot()["roster"];
    int n = 0;
    for(uint i = 0; i < here.size(); ++i) {
        if(!here[i]["spectator"].asBool()) ++n;
    }
    return n;
}

// Someone faces someone: two fighters (free for all), or two sides with someone on them.
// A fighter without a side (none given yet) faces everyone
bool Opposed(const array<int> &in ids) {
    if(ids.length() < 2) return false;
    if(side_count < 2) return true;
    int first = -1;
    for(uint k = 0; k < ids.length(); ++k) {
        int side = Side(ids[k]);
        if(side <= 0) return true;
        if(first < 0) first = side;
        else if(side != first) return true;
    }
    return false;
}

// The match's result, decided once when its last round ends (a player who leaves during the
// banners can't undo it): shown at Match over, then the way back
bool match_done = false;
string match_text = "";
bool match_live = false;   // a match is under way (Waiting between its rounds plans the same match again)

string ArenaLimit() {
    if(!camp_match || arena_card["match"].asString() == "points") return "First to " + max_points;
    return max_points + " " + arena_card["match"].asString();
}

string WinnerLabel(int id) {
    return Side(id) == 0 ? PlayerName(id) : "Team " + Side(id);
}

// The match's winner ("" a draw): a fighter, or "Team N"
string MatchWinner() {
    int best = -1;
    bool tied = false;
    for(uint i = 0; i < roster.length(); ++i) {
        if(best < 0 || points[i] > points[best]) {
            best = i;
            tied = false;
        } else if(points[i] == points[best] && (side_count == 0 || Side(roster[i]) != Side(roster[best]))) tied = true;
    }
    return tied || best < 0 ? "" : WinnerLabel(roster[best]);
}

string MatchResult() {
    string winner = MatchWinner();
    return winner == "" ? "Draw!" : winner + " wins the match!";
}

// The camp's results board ranks this (Lobby::ArenaResult): each fighter with its side and points,
// bots marked, and each side's points
void ReportResult() {
    if(!camp_match || !Online_LobbyIsHost()) return;
    JSON doc;
    JSONValue root(JSONobjectValue);
    string winner = MatchWinner();
    root["outcome"] = JSONValue(winner == "" ? "draw" : "win");
    root["winner"] = JSONValue(winner);
    root["text"] = JSONValue(match_text);
    if(side_count >= 2) {
        JSONValue sides(JSONarrayValue);
        for(int s = 1; s <= side_count; ++s) sides.append(JSONValue(side_points[s]));
        root["sides"] = sides;
    }
    JSONValue fighters(JSONarrayValue);
    for(uint i = 0; i < roster.length(); ++i) {
        JSONValue f(JSONobjectValue);
        int player = Online_GetCharacterPlayer(roster[i]);
        f["player"] = JSONValue(player);
        f["name"] = JSONValue(PlayerName(roster[i]));
        f["side"] = JSONValue(Side(roster[i]));
        f["points"] = JSONValue(points[i]);
        f["bot"] = JSONValue(bots.find(roster[i]) >= 0);
        fighters.append(f);
    }
    root["fighters"] = fighters;
    doc.getRoot() = root;
    Online_LobbyArenaResult(doc.writeString());
}

void FinishMatch(bool recap = false) {
    match_text = MatchResult();
    ReportResult();
    match_done = true;
    if(recap) return;  // keep the last round's banner, with the result already frozen
    Show(match_text);
    SetPhase(kMatchOver);
    match_live = false;
}

#include "arena/snapshot.as"
#include "arena/round.as"

void Init(string str) {
    level.GetScriptParams().AddInt("Online Arena", 1);  // shared with level.as / coop_revive
    JSON rules;
    if(Online_LobbyState() == "playing" && rules.parseString(Online_LobbyCard()) && rules.getRoot()["mode"].asString() == "arena") {
        arena_card = rules.getRoot();
        camp_match = true;
        ladder = arena_card["ladder"].asBool();
        side_count = arena_card["teams"].asInt();
        kArenaShields = arena_card["shields"].asInt();
        max_points = arena_card["limit"].asInt();
    }
    PlaySong("sub-arena-loop");
    QueueSegment("fight1-ver1");
    @imGUI = CreateIMGUI();
    ArenaCanvas();
    if(GetCurrLevelRelPath().findFirst("_gen/") < 0) {  // (nobody watches in a field in the woods)
        audience_sound_handle = PlaySoundLoop(level.GetPath("crowd_sound"), 0.0f);
    }
    FindMarkers();

    if(Online_IsClient()) {
        return;  // the host's matches, the host's characters
    }

    // The levels have no character: the host's own, on the first marker
    // (players who join get theirs from the engine, beside it)
    if(marker_ids.length() > 0) {
        Object@ marker = ReadObjectFromID(marker_ids[0]);
        int id = CreateObject(level.GetPath("char_player"), true);
        Object@ obj = ReadObjectFromID(id);
        obj.SetTranslation(marker.GetTranslation());
        vec4 r = marker.GetRotationVec4();
        obj.SetRotation(quaternion(r.x, r.y, r.z, r.a));
        obj.SetPlayer(true);
        Online_AnnounceObject(id, level.GetPath("char_player"));  // made while loading: guests get it now, before its team
        ScriptParams@ params = obj.GetScriptParams();
        params.AddIntCheckbox("No Save", true);
        params.SetString("Teams", "player" + id);
    }
    SetPhase(kWaiting);
}

bool HasFocus() {
    return false;
}

void Update() {
    msh.Update();
    UpdateCrowd();

    if(the_time > next_shields) {
        next_shields = the_time + 1.0f;
        OwnShields();
    }

    if(Online_IsHosting()) {
        HostUpdate();
        PublishState();
    } else if(!requested_state && arena_seq == 0) {
        requested_state = true;
        level.SendMessage("ohr arena state");
    }
    ArenaHolds();
    UpdateArenaHUD();

    if(the_time > next_looks) {
        next_looks = the_time + 0.25f;
        TeamLooks();
    }
}

// Who is on whose side, seen on the fighters themselves: their clothes in the team's colour and
// a soft light of it on their edges (what can't be dyed, a wolf, has only that). Each machine
// draws it for itself from the snapshot; nobody's own colours change. Dimmer on the fallen
float next_looks = 0.0f;

void TeamLooks() {
    string look = arena_state.isMember("look") ? arena_state["look"].asString() : "both";
    JSONValue fighters = arena_state["fighters"];

    for(int i = 0, num = GetNumCharacters(); i < num; ++i) {
        MovementObject@ char = ReadCharacter(i);
        int k = arena_ids.find(char.GetID());
        int side = k >= 0 && look != "off" && uint(k) < fighters.size() ? fighters[k]["side"].asInt() : 0;

        if(side < 1 || side >= int(side_ink.length())) {
            char.team_cloth = 0.0f;
            char.team_glow = 0.0f;
            continue;
        }

        char.team_dye = kSideDye[side];
        char.team_ink = vec3(side_ink[side].x, side_ink[side].y, side_ink[side].z);
        char.team_cloth = 1.0f;
        char.team_glow = look != "both" ? 0.0f : (char.GetIntVar("knocked_out") == _awake ? 1.0f : 0.35f);
    }
}

// Knockout shields for the characters this machine runs (its player's; the
// host's also the bots)
void OwnShields() {
    for(int i = 0, num = GetNumCharacters(); i < num; ++i) {
        MovementObject@ char = ReadCharacter(i);
        if(!((char.controlled && !char.remote) || bots.find(char.GetID()) >= 0)) {
            continue;
        }
        Object@ obj = ReadObjectFromID(char.GetID());
        ScriptParams@ params = obj.GetScriptParams();
        if(!params.HasParam("Knockout Shield")) {
            params.AddInt("Knockout Shield", kArenaShields);
            obj.UpdateScriptParams();
        } else if(params.GetInt("Knockout Shield") != kArenaShields) {
            params.SetInt("Knockout Shield", kArenaShields);
            obj.UpdateScriptParams();
        }
    }
}

void ReceiveMessage(string msg) {
    TokenIterator token_iter;
    token_iter.Init();
    if(!token_iter.FindNextToken(msg)) {
        return;
    }
    string token = token_iter.GetToken(msg);

    if(token == "ohr" && Online_IsHosting() && token_iter.FindNextToken(msg) &&
       token_iter.FindNextToken(msg) && token_iter.GetToken(msg) == "arena" &&
       token_iter.FindNextToken(msg) && token_iter.GetToken(msg) == "state") {
        snapshot_dirty = true;  // no client-supplied state, just refresh after loading
        return;
    }
    if(token == "ohl" && Online_IsClient()) {
        if(!token_iter.FindNextToken(msg) || token_iter.GetToken(msg) != "arena" || !token_iter.FindNextToken(msg)) {
            return;
        }
        string what = token_iter.GetToken(msg);
        if(what == "state") {
            ReceiveState(msg);
        } else if(what == "text" && arena_seq == 0) {
            ShowLocal(msg.length() > 15 ? msg.substr(15) : "");  // "ohl arena text " + text
        } else if(what == "score" && arena_seq == 0) {
            ReceiveScore(msg);
        } else if(what == "fight") {
            if(arena_seq == 0) phase = kFighting;  // legacy host
            if(InRound(ArenaSelf())) HealOwn();
            msh.StartFight();
        } else if(what == "over") {
            if(arena_seq == 0) phase = kRoundOver;
            msh.MatchEnded();
        } else if(what == "disarm") {
            if(arena_seq == 0) phase = kIntro;
            DisarmAll();
        } else if(what == "become" && token_iter.FindNextToken(msg)) {
            // "become #<char> <path>": ours switches here (the engine tells the others)
            string ref = token_iter.GetToken(msg);
            int id = ref.length() > 1 ? atoi(ref.substr(1)) : -1;
            if(token_iter.FindNextToken(msg) && MovementObjectExists(id) && ReadCharacterID(id).controlled && !ReadCharacterID(id).remote) {
                Become(id, token_iter.GetToken(msg));
            }
        }
        return;
    }

    if(token == "dispose_level") {
        if(audience_sound_handle != -1) StopSound(audience_sound_handle);
    } else if(token == "character_died") {
        audience_excitement += 4.0f;
    } else if(token == "character_knocked_out") {
        audience_excitement += 3.0f;
    } else if(token == "character_start_flip" || token == "character_start_roll") {
        audience_excitement += 0.4f;
    } else if(token == "character_failed_flip") {
        audience_excitement += 1.0f;
    } else if(token == "item_hit") {
        audience_excitement += 1.5f;
    } else if(token == "knocked_over" || token == "character_thrown") {
        audience_excitement += 1.5f;
    } else if(token == "passive_blocked") {
        audience_excitement += 0.5f;
    } else if(token == "active_blocked" || token == "dodged" || token == "character_throw_escape") {
        audience_excitement += 0.7f;
    } else if(token == "character_attack_feint" || token == "character_attack_missed") {
        audience_excitement += 0.4f;
    } else if(token == "cut") {
        audience_excitement += 2.0f;
    }
}

// ---- host: the match -------------------------------------------------------

void SetPhase(ArenaPhase p) {
    snapshot_dirty = true;
    if(p == kFighting) standing = round_fighters;
    phase = p;
    if(camp_match) Online_LobbyStatsPaused(p != kFighting);  // (the camp's KOs: the fight's only)
    phase_time = the_time;
    intro_step = 0;
}

void HostUpdate() {
    float t = the_time - phase_time;
    DropGonePlayers();
    if(phase == kFighting) CheckStanding();

    // No new round if the clock runs out while waiting or between rounds.
    if((phase == kRoundOver || phase == kWaiting) && MinutesUp()) {
        match_left = 0.0f;  // FinishMatch stops the live clock before the snapshot
        FinishMatch();
        return;
    }
    if(phase == kWaiting) {
        // A camp match starts with everyone who left the camp for it (their levels load at
        // different speeds), or after 20 s without the late ones
        if(!match_live && camp_match && int(Players().length()) < CampFighters() && t < 20.0f) {
            if(shown_text != "Waiting for everyone to arrive") {
                Show("Waiting for everyone to arrive");
            }
            return;
        }
        if(Players().length() + WantedBots() >= 2) {
            if(shown_text != "" && shown_text != "Waiting for an opponent" && shown_text != "Waiting for everyone to arrive") {
                Show("");
            }
            if(t > 3.0f) {
                if(match_live) {
                    StartRound();  // (the same match: someone left before a fight, planned again)
                } else {
                    NewMatch();
                }
            }
        } else {
            phase_time = the_time;
            if(shown_text != "Waiting for another player") {
                Show("Waiting for another player");
            }
        }
    } else if(phase == kIntro && !Opposed(round_fighters)) {
        // Someone left before the fight: nobody to face; this round is planned again
        --round_number;
        SendScore();
        SetPhase(kWaiting);
        Show("Waiting for an opponent");
    } else if(phase == kIntro) {
        if(clear_pending && t > 0.3f) {
            clear_pending = false;
            ClearWeapons();
            if(become_pending) {
                become_pending = false;
                SendBecome();
            }
        }
        if(place_pending && t > 0.7f) {
            place_pending = false;
            PlaceFighters();
        }
        if(arm_pending && t > arm_at) {
            arm_pending = false;
            ArmPlayers();
        }
        if(!arm_pending && !place_pending && !starts_checked && t > arm_at + 0.3f) VerifyStarts();
        // First a round title, then one second per count. Later rounds
        // overlap setup with the recap (0.5 s recap + 1.5 s placement).
        if(round_number == 1 && int(t) > intro_step && intro_step < 3) {
            ++intro_step;
            Show("" + (4 - intro_step));
        } else if(round_number > 1 && intro_step == 0 && t >= 0.7f) {
            Show("Round " + round_number);
            intro_step = 1;
        }
        float fight_at = round_number == 1 ? 4.0f : 1.5f;
        // A random character switch arms at 1.4s. Give VerifyStarts its
        // check and a short replication window before releasing the pair.
        if(ladder) fight_at = max(fight_at, arm_at + 0.5f);
        if(ladder && t > fight_at + 3.0f && !AllUp()) {
            --round_number;
            StartRound();  // retry placement, never start a short duel
        } else if(t > fight_at && (AllUp() || (!ladder && t > fight_at + 3.0f))) {
            Show("Fight!");
            SetPhase(kFighting);
            ArenaHolds();  // (released first: the bots' AI ignores a held, static fighter it's told to notice)
            BotsFight();
            if(InRound(ArenaSelf())) HealOwn();
            level.SendMessage("ohl arena fight");
            msh.StartFight();
        }
    } else if(phase == kFighting) {
        if(t > 2.0f && shown_text == "Fight!") {
            Show("");
        }
        array<int> up;
        for(uint k = 0; k < round_fighters.length(); ++k) {
            if(Up(round_fighters[k])) {
                up.insertLast(round_fighters[k]);
            }
        }
        round_left = max(0.0f, round_cap - t);
        // (the opposition gone by leaving, not by knockouts: the round goes to who's left)
        bool forfeit = !Opposed(round_fighters);
        if(!Opposed(up) || forfeit || round_left <= 0.0f) {
            round_winner = LeaderAtHorn(up);
            if(ladder) {
                if(forfeit && round_fighters.length() == 1) round_winner = round_fighters[0];
                RecordDuel();
            }
            if(round_winner != -1) {
                if(side_count > 1) {
                    ++side_points[Side(round_winner)];
                    for(uint i = 0; i < roster.length(); ++i) points[i] = side_points[Side(roster[i])];
                } else ++points[roster.find(round_winner)];
                Show(WinnerLabel(round_winner) + (forfeit ? " wins the round: nobody left to face!" : " wins the round!"));
            } else {
                Show("Nobody wins the round!");
            }
            // Decided now, not after the banner (a leaver can't undo it)
            int at = roster.find(round_winner);
            string rule = ArenaRule();
            SendScore();
            level.SendMessage("ohl arena over");
            msh.MatchEnded();
            SetPhase(kRoundOver);
            if(MinutesUp()) {
                match_left = 0.0f;
                FinishMatch();  // after the final point, before a winner can leave
            } else if((rule == "rounds" && round_number >= max_points) ||
                      (rule == "points" && at >= 0 && points[at] >= max_points)) {
                FinishMatch(true);
            }
        }
    } else if(phase == kRoundOver) {
        if(t > (match_done ? 3.0f : 0.5f)) {
            if(match_done) {
                Show(match_text);
                SetPhase(kMatchOver);
                match_live = false;
            } else {
                StartRound();  // (nobody left to face: it waits, the match's points kept)
            }
        }
    } else if(phase == kMatchOver) {
        if(t > 4.0f) {
            if(camp_match && !arena_card["continue"].asBool()) {
                if(Online_LobbyState() == "playing") {
                    Online_LobbyBackToCamp();
                    LoadLevel(Online_LobbyCampPath());
                }
                return;
            }
            if(camp_match && arena_card["level"].asString().findFirst("Data/Levels/_gen/") == 0) {  // (camp_level.as kGenArena: a new map for every match)
                string next = Online_GenerateArena(max(2, max(arena_card["bots"].asInt(), int(Players().length()))), side_count, ladder);
                if(next != "") {
                    LoadLevel(next);
                    return;
                }
            }
            NewMatch();
        }
    }

}

void NewMatch() {
    arena_kos.deleteAll();
    match_done = false;
    match_text = "";
    match_live = true;
    SetUpMatch();
    match_start = the_time;
    for(uint i = 0; i < side_points.length(); ++i) side_points[i] = 0;
    if(camp_match) max_points = arena_card["limit"].asInt();
    roster.resize(0);
    points.resize(0);
    round_fighters.resize(0);
    if(ladder) SeedLadder();
    round_number = 0;
    StartRound();
}

void StartRound() {
    ++round_number;
    if(ladder && phase == kRoundOver) RotateDuel();

    array<int> players = Players();
    for(uint k = 0; k < players.length(); ++k) {
        if(!ladder) QueueFighter(players[k], false);
        EnterArena(players[k]);
    }
    SyncBots();
    for(uint k = 0; k < bots.length(); ++k) EnterArena(bots[k]);
    ArenaSides();
    if(ladder) NextDuel();
    else round_fighters = roster;
    if(!Opposed(round_fighters)) {  // (one side only, or one fighter: no round)
        --round_number;
        SendScore();
        SetPhase(kWaiting);
        Show("Waiting for an opponent");
        return;
    }
    // Every weapon from before goes, in hands and on the ground (this round's
    // are made new). First every machine empties the hands and sheaths of the
    // characters it has (a script kept one deleted under it: "There is no item
    // object"), then they are deleted
    DisarmAll();
    level.SendMessage("ohl arena disarm");
    clear_pending = true;

    // A randomizer round switches everyone (with the deletes) and places them
    // after (a body switched where it stood came out stuck in walls and floors)
    PlanRandomizer();
    place_pending = become_pending;
    if(become_pending) {
        arm_at = 1.4f;
    } else {
        PlaceFighters();
        arm_at = 1.0f;
    }
    arm_pending = true;  // (ArmPlayers, after the old weapons are gone everywhere)

    SendScore();
    if(round_number == 1 || phase != kRoundOver) Show("Round " + round_number);
    SetPhase(kIntro);
}

// Every fighter to its spot, stood up (and the bots held until "Fight!")
void PlaceFighters() {
    PlanStarts();
    for(uint k = 0; k < round_fighters.length(); ++k) {
        int id = round_fighters[k];
        Online_PlaceAvatar(id, plan_pos[k], plan_facing[k]);
        if(bots.find(id) >= 0) {
            ReadCharacterID(id).ReceiveScriptMessage("set_combat_allowed false");  // (until "Fight!")
        }
    }
    starts_checked = false;

    float nearest = 1000.0f;
    for(uint i = 0; i < round_fighters.length(); ++i) {
        for(uint j = i + 1; j < round_fighters.length(); ++j) {
            int side = Side(round_fighters[i]);
            if(side == 0 || side != Side(round_fighters[j])) nearest = min(nearest, distance(plan_pos[i], plan_pos[j]));
        }
    }
    Log(info, "arena: the nearest opponents start " + nearest + " m apart");
}

// ---- host: fair starts --------------------------------------------------------

array<vec3> plan_pos;      // where each active fighter starts this round
array<vec3> plan_facing;
array<string> plan_gear;   // what it holds ("" nothing)
bool starts_checked = false;

vec3 FacingMiddle(const vec3 &in from) {
    vec3 to_middle = arena_center - from;
    to_middle.y = 0.0f;
    return length(to_middle) > 0.1f ? normalize(to_middle) : vec3(0.0f, 0.0f, 1.0f);
}

// A thrown weapon finds its target within 10 m (aschar.as GetThrowTarget; a spear 20): opponents
// start further apart than that where the arena has the room, or a throw at "Fight!" was a kill
const float kOutOfThrow = 11.5f;

// A generated arena has starts all over it: every round begins somewhere else. (The game's own arenas have rooms and ledges, and
// markers that mind them: there the best places are taken, always the same)
bool StartsAnywhere() {
    return level.GetScriptParams().HasParam("Arena") && spots.length() > 8;
}

void Shuffle(array<int> &inout list) {
    for(int i = int(list.length()) - 1; i > 0; --i) {
        const int j = rand() % (i + 1), held = list[i];
        list[i] = list[j];
        list[j] = held;
    }
}

// `count` spots out of each other's throwing range, any of the ways there are, in any order. Empty when there is none
array<int> SpotsAnywhere(uint count, float enough) {
    array<int> all, best;
    float best_least = 0.0f;
    for(uint i = 0; i < spots.length(); ++i) all.insertLast(int(i));
    for(int tries = 0; tries < 60; ++tries) {
        Shuffle(all);
        array<int> picked;
        float least = 1.0e6f;
        for(uint i = 0; i < all.length() && picked.length() < count; ++i) {
            float nearest = 1.0e6f;
            for(uint j = 0; j < picked.length(); ++j) nearest = min(nearest, distance(spots[all[i]], spots[picked[j]]));
            // (nobody walks across the whole field to the first fight either)
            if(nearest < enough || (picked.length() > 0 && nearest > 32.0f)) continue;
            picked.insertLast(all[i]);
            least = min(least, nearest);
        }
        if(picked.length() == count) return picked;
        if(picked.length() > best.length()) best = picked;
    }
    if(enough > kOutOfThrow) return SpotsAnywhere(count, max(kOutOfThrow, enough - 2.0f));
    best.resize(0);
    return best;
}

// Whoever starts in the midst of the field looks at the nearest opponent, not at the middle with one behind
void FaceOpponents() {
    for(uint i = 0; i < round_fighters.length(); ++i) {
        float nearest = 1.0e6f;
        for(uint j = 0; j < round_fighters.length(); ++j) {
            int side = Side(round_fighters[i]);
            vec3 to = plan_pos[j] - plan_pos[i];
            to.y = 0.0f;
            if(i == j || (side != 0 && side == Side(round_fighters[j])) || length(to) < 0.5f || length(to) >= nearest) continue;
            nearest = length(to);
            plan_facing[i] = normalize(to);
        }
    }
}

// `count` spots far from each other: apart up to `enough` metres (past it, rather nearer the
// middle: the furthest can be in another room). From every spot in turn, always the one furthest
// from those taken; the best of these
array<int> SpotsApart(uint count, float enough) {
    array<int> best;
    float best_score = -1.0e6f;
    for(uint start = 0; start < spots.length(); ++start) {
        array<int> picked = {int(start)};
        array<float> nearest(spots.length());
        for(uint j = 0; j < spots.length(); ++j) nearest[j] = distance(spots[j], spots[start]);
        float least = enough;
        float far_out = distance(spots[start], arena_center);
        while(picked.length() < count) {
            int next = -1;
            float value = -1.0e6f;
            for(uint j = 0; j < spots.length(); ++j) {
                float v = min(nearest[j], enough) - 0.1f * distance(spots[j], arena_center);
                if(picked.find(int(j)) < 0 && v > value) {
                    value = v;
                    next = int(j);
                }
            }
            if(next < 0) break;
            least = min(least, nearest[next]);
            far_out += distance(spots[next], arena_center);
            picked.insertLast(next);
            for(uint j = 0; j < spots.length(); ++j) nearest[j] = min(nearest[j], distance(spots[j], spots[next]));
        }
        float score = least * 10.0f - 0.1f * far_out;
        if(score > best_score) {
            best_score = score;
            best = picked;
        }
    }
    return best;
}

// Free for all: spots far from each other. Sides: each side around its own anchor, the anchors
// far from each other; the sides take their nearest free spots in turn (no side gets all the
// good ones) out of the others' throwing range, else the safe ground beside the anchor
void PlanStarts() {
    uint n = round_fighters.length();
    plan_pos.resize(n);
    plan_facing.resize(n);
    if(ladder && n == 2 && spots.length() >= 2) {
        // Prefer level terrain and a pair straddling the middle, about
        // 15 m apart. The farthest markers can be in different rooms.
        if(StartsAnywhere()) {
            array<int> ends;  // (level with each other, and not further apart than a duel wants)
            for(uint i = 0; i < spots.length(); ++i)
                for(uint j = 0; j < spots.length(); ++j) {
                    float apart = distance(spots[i], spots[j]);
                    if(apart >= 12.0f && apart <= 20.0f && abs(spots[i].y - spots[j].y) < 1.2f) ends.insertLast(int(i * 1000 + j));
                }
            if(ends.length() > 0) {
                int pair = ends[rand() % ends.length()];
                plan_pos[0] = spots[pair / 1000];
                plan_pos[1] = spots[pair % 1000];
                FaceOpponents();
                return;
            }
        }
        float best = -1.0f;
        for(uint i = 0; i < spots.length(); ++i) {
            for(uint j = i+1; j < spots.length(); ++j) {
                vec3 delta = spots[j] - spots[i];
                delta.y = 0.0f;
                if(length(delta) < 0.5f) continue;
                float cost = distance((spots[i] + spots[j]) * 0.5f, arena_center)
                           + 3.0f * abs(spots[i].y - spots[j].y) + abs(length(delta) - 15.0f)
                           + (length(delta) < kOutOfThrow ? 20.0f : 0.0f);
                if(best >= 0.0f && cost >= best) continue;
                best = cost;
                plan_pos[0] = spots[i];
                plan_pos[1] = spots[j];
                plan_facing[0] = normalize(delta);
                plan_facing[1] = plan_facing[0] * -1.0f;
            }
        }
        if(best >= 0.0f) return;
    }
    if(side_count < 2 || spots.length() < 2) {
        array<int> apart;
        if(StartsAnywhere()) apart = SpotsAnywhere(min(n, spots.length()), 14.0f);
        bool anywhere = apart.length() > 0;
        if(!anywhere) apart = SpotsApart(min(n, spots.length()), 14.0f);
        for(uint k = 0; k < n; ++k) {
            SpotFor(k, plan_pos[k], plan_facing[k]);
            if(k < apart.length()) {
                plan_pos[k] = spots[apart[k]];
                plan_facing[k] = FacingMiddle(plan_pos[k]);
            }
        }
        if(anywhere) FaceOpponents();
        return;
    }
    array<int> apart;
    if(StartsAnywhere()) apart = SpotsAnywhere(uint(side_count), 18.0f);
    bool anywhere = apart.length() > 0;
    if(!anywhere) apart = SpotsApart(uint(side_count), 18.0f);
    array<vec3> anchor;
    for(int s = 0; s < side_count; ++s) anchor.insertLast(spots[apart[uint(s) % apart.length()]]);
    array<bool> taken(spots.length(), false);
    array<int> placed(side_count + 1, 0);
    array<bool> done(n, false);
    for(uint round = 0; round < n; ++round) {
        bool any = false;
        for(int s = 1; s <= side_count; ++s) {
            int k = -1;
            for(uint i = 0; i < n && k < 0; ++i) if(!done[i] && Side(round_fighters[i]) == s) k = int(i);
            if(k < 0) continue;
            any = true;
            done[k] = true;
            vec3 base = anchor[s - 1];
            int best = -1;
            for(uint i = 0; i < spots.length(); ++i) {
                if(taken[i] || (best >= 0 && distance(spots[i], base) >= distance(spots[best], base))) continue;
                // (its own anchor is always its; else out of range of the others' and of who stands there)
                bool clear = distance(spots[i], base) < 0.5f;
                if(!clear && distance(spots[i], base) < 10.0f) {
                    clear = true;
                    for(int o = 0; o < side_count; ++o)
                        if(o != s - 1 && distance(spots[i], anchor[o]) < kOutOfThrow) clear = false;
                    for(uint e = 0; e < n; ++e)
                        if(done[e] && int(e) != k && Side(round_fighters[e]) != s && distance(spots[i], plan_pos[e]) < kOutOfThrow) clear = false;
                }
                if(clear) best = int(i);
            }
            // (a spot nearer another side's anchor stays theirs)
            if(best >= 0) {
                for(int o = 0; o < side_count; ++o) {
                    if(o != s - 1 && distance(spots[best], anchor[o]) < distance(spots[best], base) * 0.8f) best = -1;
                    if(best < 0) break;
                }
            }
            plan_facing[k] = FacingMiddle(base);
            if(best >= 0) {
                taken[best] = true;
                plan_pos[k] = spots[best];
                plan_facing[k] = FacingMiddle(spots[best]);
            } else {
                plan_pos[k] = Online_SafeSpotNear(base, plan_facing[k], ++placed[s]);
            }
        }
        if(!any) break;
    }
    for(uint k = 0; k < n; ++k) {
        if(!done[k]) SpotFor(k, plan_pos[k], plan_facing[k]);  // (no side yet)
    }
    if(anywhere) FaceOpponents();
}

// Shortly before "Fight!": anyone not at their start (a lost placement) is placed again, and
// anyone missing their weapon is armed again; once a round
void VerifyStarts() {
    starts_checked = true;
    for(uint k = 0; k < round_fighters.length() && k < plan_pos.length(); ++k) {
        int id = round_fighters[k];
        if(!MovementObjectExists(id)) continue;
        MovementObject@ mo = ReadCharacterID(id);
        if(distance(mo.position, plan_pos[k]) > 3.0f) {
            Log(info, "arena: " + PlayerName(id) + " not at the start, placed again");
            Online_PlaceAvatar(id, plan_pos[k], plan_facing[k]);
        }
        if(k < plan_gear.length() && plan_gear[k] != "" && mo.GetArrayIntVar("weapon_slots", 1) == -1 &&  // (aschar.as _held_right, _held_left)
           mo.GetArrayIntVar("weapon_slots", 0) == -1) {
            Log(info, "arena: " + PlayerName(id) + " without its weapon, armed again");
            Arm(id, plan_gear[k], _at_grip);
        }
    }
}

// The round's weapons. Half a second after the old ones were deleted: a hand
// still holding one turns a new weapon away (aschar.as HandleEditorAttachment),
// and the deletes reach every machine first (NotifyItemDetach empties the hand)
void ArmPlayers() {
    string gear = camp_match ? arena_card["weapons"].asString() : "map";
    plan_gear.resize(0);
    plan_gear.resize(round_fighters.length());
    if(gear == "none") return;
    if(gear == "center") {  // one weapon on the ground in the middle: a race for it
        int item_id = CreateObject(RandomWeaponPath(), true);
        Object@ item = ReadObjectFromID(item_id);
        vec3 middle = ladder ? (plan_pos[0] + plan_pos[1]) * 0.5f : arena_center;
        item.SetTranslation(Online_SafeSpotNear(middle, vec3(0.0f, 0.0f, 1.0f), 0) + vec3(0.0f, 0.5f, 0.0f));
        item.GetScriptParams().AddIntCheckbox("No Save", true);
        round_items.insertLast(item_id);
        return;
    }
    // The setup's weapons, the same for all: a setup that arms only some (Waterfall's "Two versus
    // One": one knife, one bare hand) arms everyone with its weapon
    string same = "";
    bool uneven = false;
    for(uint k = 0; k < round_fighters.length() && spot_weapons.length() > 0; ++k) {
        string w = spot_weapons[k % spot_weapons.length()];
        if(same == "") same = w;
        if(w != spot_weapons[0]) uneven = true;
    }
    // A wolf cannot take a weapon. Neither duelist gets a head start.
    if(ladder) {
        for(uint k = 0; k < round_fighters.length(); ++k)
            if(ReadCharacterID(round_fighters[k]).GetIntVar("species") == 1) return;
    }
    int picked = ArenaWeaponIndex(gear);
    string everyone = picked >= 0 ? kArenaWeapons[picked][2] : gear == "same" || (gear == "random" && ladder) ? RandomWeaponPath() : "";
    for(uint k = 0; k < round_fighters.length(); ++k) {
        int id = round_fighters[k];
        bool random = random_round && k < rnd_hand.length();
        string weapon = random ? rnd_hand[k] : (spot_weapons.length() > 0 ? spot_weapons[k % spot_weapons.length()] : "");
        if(!random && uneven) weapon = same;
        if(!MovementObjectExists(id) || ReadCharacterID(id).GetIntVar("species") == 1 || (random && rnd_wolf[k])) {
            continue;  // (aschar.as _wolf: no hands)
        }
        if(gear != "map") weapon = everyone != "" ? everyone : RandomWeaponPath();
        if(weapon != "") {
            Arm(id, weapon, _at_grip);
            plan_gear[k] = weapon;
        }
        if(gear == "map" && random && rnd_knife[k]) {
            Arm(id, WeaponPath("knife"), _at_sheathe);
        }
    }

    if(gear != "map") return;
    for(uint k = 0; k < item_paths.length(); ++k) {
        // (not at anyone's feet: a pickup on a start goes two and a half metres towards the middle)
        vec3 at = item_spots[k];
        for(uint f = 0; f < plan_pos.length(); ++f) {
            if(distance(at, plan_pos[f]) < 1.5f) {
                at += FacingMiddle(at) * 2.5f;
                break;
            }
        }
        int item_id = CreateObject(item_paths[k], true);
        Object@ item = ReadObjectFromID(item_id);
        item.SetTranslation(at + vec3(0.0f, 0.5f, 0.0f));
        item.GetScriptParams().AddIntCheckbox("No Save", true);
        round_items.insertLast(item_id);
    }
}

// Every character here lets go of what it holds and carries (every machine,
// before the host deletes the old weapons)
const string kDisarm = "for(int s = 0; s < 6; ++s) { int w = weapon_slots[s]; if(w != -1) { "
                       "if(ItemExists(w)) { this_mo.DetachItem(w); } NotifyItemDetach(w); } } ";

void DisarmAll() {
    for(int i = 0, num = GetNumCharacters(); i < num; ++i) {
        ReadCharacter(i).Execute(kDisarm);
    }
}

// The weapons the matches made (ours, and any "No Save" one: the level's own
// stay), wherever they are
void ClearWeapons() {
    array<int> @items = GetObjectIDsType(_item_object);
    for(uint k = 0; k < items.length(); ++k) {
        if(round_items.find(items[k]) >= 0 || ReadObjectFromID(items[k]).GetScriptParams().HasParam("No Save")) {
            QueueDeleteObjectID(items[k]);
        }
    }
    round_items.resize(0);
}

void Arm(int id, const string &in weapon, AttachmentType how) {
    int item_id = CreateObject(weapon, true);
    Object@ item = ReadObjectFromID(item_id);
    item.SetTranslation(ReadCharacterID(id).position);
    item.GetScriptParams().AddIntCheckbox("No Save", true);
    ReadObjectFromID(id).AttachItem(item, how, false);
    round_items.insertLast(item_id);
}

// ---- host: the randomizer ---------------------------------------------------

bool ArenaRandomizer() {
    if(camp_match) return arena_card["random"].asBool();
    return ConfigHasKey("oo_arena_random") && GetConfigValueBool("oo_arena_random");
}

// This round's characters and gear (on: random for everyone; switched off:
// the players their own characters back, the bots stay as they are)
void PlanRandomizer() {
    random_round = ArenaRandomizer();
    rnd_paths.resize(0);
    rnd_hand.resize(0);
    rnd_knife.resize(0);
    rnd_wolf.resize(0);
    bool wolf_taken = false;
    for(uint k = 0; k < round_fighters.length(); ++k) {
        if(random_round) {
            int s = RandomSpecies(ladder || wolf_taken);  // both duelists need hands
            wolf_taken = wolf_taken || s == 4;
            const array<string>@ kinds = kRndCharacters[s];
            rnd_paths.insertLast("Data/Characters/" + kinds[rand() % int(kinds.length())] + ".xml");
            rnd_wolf.insertLast(s == 4);
            rnd_hand.insertLast(ladder && k > 0 ? rnd_hand[0] : rand() % 9 < 2 ? "" : RandomWeaponPath());
            rnd_knife.insertLast(ladder && k > 0 ? rnd_knife[0] : rand() % 10 < 3);
        } else {
            rnd_paths.insertLast(random_last && bots.find(round_fighters[k]) < 0 ? "own" : "");
            rnd_wolf.insertLast(false);
            rnd_hand.insertLast("");
            rnd_knife.insertLast(false);
        }
    }
    become_pending = random_round || random_last;
    random_last = random_round;
}

// Each machine switches its own characters: the host its own and the bots
void SendBecome() {
    for(uint k = 0; k < round_fighters.length() && k < rnd_paths.length(); ++k) {
        int id = round_fighters[k];
        if(rnd_paths[k] == "" || !MovementObjectExists(id)) {
            continue;
        }
        MovementObject@ char = ReadCharacterID(id);
        if(bots.find(id) >= 0 || (char.controlled && !char.remote)) {
            Become(id, rnd_paths[k]);
        } else {
            level.SendMessage("ohl arena become #" + id + " " + rnd_paths[k]);
        }
    }
}

// A character this machine runs becomes `path` ("own": the player's own choice)
void Become(int id, const string &in path) {
    string p = path;
    if(p == "own") {
        p = GetConfigValueString("mp_character");
        if(p == "" || !FileExists(p)) {
            p = level.GetPath("char_player");
        }
    }
    if(p == "" || !FileExists(p)) {
        return;
    }
    ReadCharacterID(id).Execute(kDisarm + "SwitchCharacter(\"" + p + "\"); FixDiscontinuity();");  // (SwitchCharacter detaches all but kept the sheaths named)
    if(path == "own") {
        Online_RestoreOwnCharacter();  // (its colours, as the menu set them)
    }
}

// The players' characters here, in join order
array<int> Players() {
    array<int> ids;
    array<PlayerState>@ states = GetPlayerStates();
    for(uint k = 0; k < states.length(); ++k) {
        int id = states[k].avatar_id;
        if(id >= 0 && MovementObjectExists(id) && ids.find(id) < 0) {
            ids.insertLast(id);
        }
    }
    return ids;
}

// Players who left drop out; one who just joined fights for themselves
// (the engine gave them the host's team)
void DropGonePlayers() {
    array<int> players = Players();
    for(int k = int(bots.length()) - 1; k >= 0; --k) {
        if(!MovementObjectExists(bots[k])) {
            bots.removeAt(k);
        }
    }
    for(int k = int(roster.length()) - 1; k >= 0; --k) {
        if(players.find(roster[k]) < 0 && bots.find(roster[k]) < 0) {
            int at = round_fighters.find(roster[k]);
            if(at >= 0) round_fighters.removeAt(at);
            int line = duel_queue.find(roster[k]);
            if(line >= 0) duel_queue.removeAt(line);
            if(roster[k] == champion) {
                champion = -1;
                streak = 0;
            }
            roster.removeAt(k);
            points.removeAt(k);
            snapshot_dirty = true;
        }
    }
    for(uint k = 0; k < players.length(); ++k) {
        if(ladder && match_live && !match_done && phase != kRoundOver) EnterArena(players[k]);
        QueueFighter(players[k], ladder ? !InRound(players[k]) : phase != kWaiting && roster.find(players[k]) < 0);
        OwnTeam(players[k]);
    }
    if(ladder) {
        for(uint k = 0; k < bots.length(); ++k) QueueFighter(bots[k], !InRound(bots[k]));
    }
}

void OwnTeam(int id) {
    Object@ obj = ReadObjectFromID(id);
    ScriptParams@ params = obj.GetScriptParams();
    string tag = Side(id) > 0 ? "side" + Side(id) : "player" + id;
    if(params.GetString("Teams") != tag) {
        params.SetString("Teams", tag);
        obj.UpdateScriptParams();
    }
}

bool Up(int id) {
    return MovementObjectExists(id) && ReadCharacterID(id).GetIntVar("knocked_out") == _awake;
}

bool AllUp() {
    for(uint k = 0; k < round_fighters.length(); ++k) {
        if(!Up(round_fighters[k]) || (ladder && !ReadObjectFromID(round_fighters[k]).GetEnabled())) {
            return false;
        }
    }
    return true;
}

string PlayerName(int id) {
    array<PlayerState>@ states = GetPlayerStates();
    for(uint k = 0; k < states.length(); ++k) {
        if(states[k].avatar_id == id && states[k].playername != "") {
            return states[k].playername;
        }
    }
    if(ObjectExists(id) && ReadObjectFromID(id).GetScriptParams().HasParam("Bot Name")) {
        return ReadObjectFromID(id).GetScriptParams().GetString("Bot Name");  // (the host's, on every machine)
    }
    return "Player";
}

void HealOwn() {
    int id = ArenaSelf();
    if(id >= 0 && MovementObjectExists(id)) {
        ReadCharacterID(id).ReceiveScriptMessage("restore_health");
        ReadCharacterID(id).Execute("attacked_by_id = -1;");
    }
}

// ---- host: bots -----------------------------------------------------------

// How many fighters the host wants the match filled up to (0: no bots)
int ArenaFighters() {
    if(camp_match) return arena_card["bots"].asInt();
    return ConfigHasKey("oo_arena_bots") ? min(8, GetConfigValueInt("oo_arena_bots")) : 2;
}

int WantedBots() {
    int fighters = ArenaFighters();
    return fighters <= 0 ? 0 : max(0, fighters - int(Players().length()));
}

// Bots in or out (round starts): the newest leave first
void SyncBots() {
    int want = WantedBots();
    // A late player joins behind even a scoring bot. Recalculate Fill to
    // from scratch on Continue, when no bot has a place to defend yet.
    if(ladder && bots.length() > 0 && roster.find(bots[0]) >= 0) want = max(want, int(bots.length()));
    while(int(bots.length()) > want) {
        int id = bots[bots.length() - 1];
        bots.removeLast();
        int at = roster.find(id);
        if(at >= 0) {
            roster.removeAt(at);
            points.removeAt(at);
        }
        if(ObjectExists(id)) {
            QueueDeleteObjectID(id);
        }
    }
    while(int(bots.length()) < want) {
        bots.insertLast(MakeBot());
    }
}

// An AI fighter of the arena's own kinds (multi_arena_enemy_spawn.as), middling
int MakeBot() {
    array<string> kinds = {"char_guard", "char_raider", "char_civ"};
    array<int> fur_channels = {1, 0, -1};
    int kind = rand() % 3;
    string path = level.GetPath(kinds[kind]);
    if(path == "") {
        path = level.GetPath("char_player");
        kind = 2;
    }
    int id = CreateObject(path, true);
    Object@ obj = ReadObjectFromID(id);
    obj.SetTranslation((spots.length() > 0 ? spots[0] : arena_center) + vec3(0.0f, 0.5f, 0.0f));
    if(fur_channels[kind] >= 0) {
        array<vec3> furs = {vec3(0.45f, 0.33f, 0.22f), vec3(0.3f, 0.3f, 0.3f), vec3(0.6f, 0.5f, 0.38f), vec3(0.18f, 0.14f, 0.1f), vec3(0.75f, 0.72f, 0.68f)};
        obj.SetPaletteColor(fur_channels[kind], furs[rand() % int(furs.length())]);
    }
    ++bot_serial;
    ScriptParams@ params = obj.GetScriptParams();
    params.AddIntCheckbox("No Save", true);
    params.AddString("Bot Name", "Bot " + bot_serial);
    params.AddInt("Knockout Shield", kArenaShields);
    params.SetString("Teams", "bot" + id);  // everyone for themselves
    float d = camp_match ? min(1.0f, 0.5f * arena_card["skill"].asInt()) : 0.5f;  // (Insane: Expert's, and its AI)
    params.SetFloat("Character Scale", mix(RangedRandomFloat(0.9f, 1.0f), RangedRandomFloat(1.0f, 1.1f), d));
    params.SetFloat("Block Follow-up", mix(RangedRandomFloat(0.01f, 0.25f), RangedRandomFloat(0.75f, 1.0f), d));
    params.SetFloat("Block Skill", mix(RangedRandomFloat(0.01f, 0.25f), RangedRandomFloat(0.5f, 0.8f), d));
    params.SetFloat("Movement Speed", mix(RangedRandomFloat(0.8f, 1.0f), RangedRandomFloat(0.9f, 1.1f), d));
    params.SetFloat("Attack Speed", mix(RangedRandomFloat(0.8f, 1.0f), RangedRandomFloat(0.9f, 1.1f), d));
    float damage = mix(RangedRandomFloat(0.3f, 0.5f), RangedRandomFloat(0.9f, 1.1f), d);
    params.SetFloat("Attack Knockback", damage);
    params.SetFloat("Attack Damage", damage);
    params.SetFloat("Aggression", RangedRandomFloat(0.25f, 0.75f));
    params.SetFloat("Ground Aggression", d);
    params.SetFloat("Damage Resistance", mix(RangedRandomFloat(0.6f, 0.8f), RangedRandomFloat(0.9f, 1.1f), d));
    obj.UpdateScriptParams();
    Log(info, "Overgrowth Online: arena bot " + id + " (" + path + ")");
    return id;
}

// "Fight!": the bots may fight, and know everyone in the match
void BotsFight() {
    for(uint k = 0; k < bots.length(); ++k) {
        if(!MovementObjectExists(bots[k]) || round_fighters.find(bots[k]) < 0) {
            continue;
        }
        MovementObject@ bot = ReadCharacterID(bots[k]);
        if(ladder) bot.ReceiveScriptMessage("restore_health");
        bot.Execute("attacked_by_id = -1;");
        bot.ReceiveScriptMessage("set_combat_allowed true");
        for(uint j = 0; j < round_fighters.length(); ++j) {
            if(round_fighters[j] != bots[k] && MovementObjectExists(round_fighters[j])) {
                bot.ReceiveScriptMessage("notice " + round_fighters[j]);
            }
        }
    }
}

// ---- host: the match setup -------------------------------------------------

void FindMarkers() {
    marker_ids.resize(0);
    marker_names.resize(0);
    marker_types.resize(0);
    array<int> @ids = GetObjectIDs();
    for(uint i = 0; i < ids.length(); ++i) {
        ScriptParams@ params = ReadObjectFromID(ids[i]).GetScriptParams();
        if(!params.HasParam("Name")) {
            continue;
        }
        string name = params.GetString("Name");
        if(name == "arena_spawn" && params.HasParam("LocName") && params.GetString("LocName") != "") {
            marker_ids.insertLast(ids[i]);
            marker_names.insertLast(params.GetString("LocName"));
            marker_types.insertLast(-1);
        } else if(name == "character_spawn") {
            marker_ids.insertLast(ids[i]);
            marker_names.insertLast("");
            marker_types.insertLast(params.HasParam("game_type") ? atoi(params.GetString("game_type")) : -1);
        }
    }
}

string WeaponPath(const string &in name) {
    string w = name;
    if(w == "any") return RandomWeaponPath();
    if(w == "knife" || w == "big_sword" || w == "sword" || w == "spear") {
        return level.GetPath("weap_" + w);
    }
    return "";
}

vec3 MarkerPos(int at) {
    return ReadObjectFromID(marker_ids[at]).GetTranslation();
}

// Spots, weapons and items from one of the level's battle setups (as
// multi_arena.as picks them), or Stucco Courtyard's spawn markers
void SetUpMatch() {
    FindMarkers();
    spots.resize(0);
    spot_weapons.resize(0);
    item_paths.resize(0);
    item_spots.resize(0);
    weapons_match = false;
    intro = "Time to fight!";
    array<int> used;

    if(!SetUpFromBattle(used)) {
        // Stucco Courtyard: a game type's markers first; a third of the
        // matches everyone gets the same weapon (arena_level.as)
        intro = "Welcome to the arena!";
        int game_type = rand() % 3;
        for(uint i = 0; i < marker_ids.length(); ++i) {
            if(marker_types[i] == game_type) {
                used.insertLast(i);
            }
        }
        if(rand() % 3 == 0) {
            spot_weapons.insertLast(WeaponPath("any"));
            weapons_match = true;
        }
    }

    // The rest of the markers for more players (not on top of a used one)
    for(uint i = 0; i < marker_ids.length(); ++i) {
        bool near = false;
        for(uint k = 0; k < used.length(); ++k) {
            if(distance(MarkerPos(i), MarkerPos(used[k])) < 1.0f) {
                near = true;
            }
        }
        if(!near) {
            used.insertLast(i);
        }
    }

    arena_center = vec3(0.0f);
    for(uint k = 0; k < used.length(); ++k) {
        spots.insertLast(MarkerPos(used[k]));
        arena_center += spots[k];
    }
    if(spots.length() > 0) {
        arena_center /= float(spots.length());
    }
    max_points = weapons_match ? 1 : 2;
}

bool SetUpFromBattle(array<int> &inout used) {
    array<int> @ids = GetObjectIDs();
    for(uint i = 0; i < ids.length(); ++i) {
        ScriptParams@ params = ReadObjectFromID(ids[i]).GetScriptParams();
        if(!params.HasParam("Name") || params.GetString("Name") != "arena_battle" || !params.HasParam("Battles")) {
            continue;
        }
        JSON battles_json = params.GetJSON("Battles");
        JSONValue battles = battles_json.getRoot()["data"]["battles"];
        if(battles.size() == 0) {
            return false;
        }
        JSONValue battle = battles[int(uint(rand()) % battles.size())];
        JSONValue teams = battle["teams"];

        // Its fighters' spots, a team's first, the next team's first, ...
        int most = 0;
        for(uint t = 0; t < teams.size(); ++t) {
            most = max(most, int(teams[t]["members"].size()));
        }
        for(int m = 0; m < most; ++m) {
            for(uint t = 0; t < teams.size(); ++t) {
                JSONValue members = teams[t]["members"];
                if(m >= int(members.size())) {
                    continue;
                }
                JSONValue member = members[m];
                int at = marker_names.find(member["location"].asString());
                if(at < 0 || used.find(at) >= 0) {
                    continue;
                }
                used.insertLast(at);
                string weapon = member.isMember("weapon") ? WeaponPath(member["weapon"].asString()) : "";
                spot_weapons.insertLast(weapon);
                if(weapon != "") {
                    weapons_match = true;
                }
            }
        }
        bool armed = false;
        for(uint k = 0; k < spot_weapons.length(); ++k) {
            armed = armed || spot_weapons[k] != "";
        }
        if(!armed) {
            spot_weapons.resize(0);
        }

        // Its weapons on the ground
        JSONValue items = battle["items"];
        for(uint k = 0; k < items.size(); ++k) {
            JSONValue item = items[k];
            int at = marker_names.find(item["location"].asString());
            string weapon = WeaponPath(item.isMember("type") ? item["type"].asString() : "any");
            if(at >= 0 && weapon != "") {
                item_paths.insertLast(weapon);
                item_spots.insertLast(MarkerPos(at));
                weapons_match = true;
            }
        }

        JSONValue attributes = battle["attributes"];
        if(attributes.isMember("intro") && attributes["intro"].asString() != "") {
            intro = attributes["intro"].asString();
        }
        return true;
    }
    return false;
}

// Player k's spot, facing the middle; more players than spots: beside them
void SpotFor(uint k, vec3 &out pos, vec3 &out facing) {
    if(spots.length() == 0) {
        pos = vec3(0.0f);
        facing = vec3(0.0f, 0.0f, 1.0f);
        return;
    }
    vec3 base = spots[k % spots.length()];
    vec3 to_middle = arena_center - base;
    to_middle.y = 0.0f;
    facing = length(to_middle) > 0.1f ? normalize(to_middle) : vec3(0.0f, 0.0f, 1.0f);
    pos = k < spots.length() ? base : Online_SafeSpotNear(base, facing, int(k / spots.length()));
}

// ---- shown ----------------------------------------------------------------

void Show(const string &in text) {
    ShowLocal(text);
    snapshot_dirty = true;
}

void ShowLocal(const string &in text) {
    if(text == shown_text) {
        return;
    }
    shown_text = text;
    arena_dirty = true;
}

void SendScore() {
    for(uint k = 0; k < roster.length(); ++k) {
        int player = Online_GetCharacterPlayer(roster[k]);
        if(player >= 0 && Online_LobbyIsHost()) Online_LobbyStat(player, "points", points[k]);
    }
    snapshot_dirty = true;
}

// "ohl arena score <max> #<char> <points> ..."
void ReceiveScore(const string &in msg) {
    TokenIterator token_iter;
    token_iter.Init();
    for(int k = 0; k < 4; ++k) {
        if(!token_iter.FindNextToken(msg)) {
            return;
        }
    }
    JSONValue s = RoundState();
    s["limit"] = JSONValue(atoi(token_iter.GetToken(msg)));
    array<int> ids;
    while(token_iter.FindNextToken(msg)) {
        string id = token_iter.GetToken(msg);
        if(!token_iter.FindNextToken(msg)) {
            break;
        }
        if(id.length() > 1 && id.substr(0, 1) == "#") {
            int actor = atoi(id.substr(1));
            ids.insertLast(actor);
            s["fighters"].append(ArenaRow(actor, atoi(token_iter.GetToken(msg)), true));
        }
    }
    ApplyState(s, ids, 0);
}

// ---- the crowd (multi_arena.as) -------------------------------------------

void UpdateCrowd() {
    float total_char_speed = 0.0f;
    int num = GetNumCharacters();
    for(int i = 0; i < num; ++i) {
        MovementObject@ char = ReadCharacter(i);
        if(char.GetIntVar("knocked_out") == _awake) {
            total_char_speed += length(char.velocity);
        }
    }
    float excitement_decay_rate = 3.0f / (1.0f + total_char_speed / 14.0f);
    audience_excitement *= pow(0.05f, 0.001f * excitement_decay_rate);
    float target_crowd_cheer_amount = audience_excitement * 0.1f + 0.15f;
    crowd_cheer_vel += (target_crowd_cheer_amount - crowd_cheer_amount) * time_step * 10.0f;
    if(crowd_cheer_vel > 0.0f) {
        crowd_cheer_vel *= 0.99f;
    } else {
        crowd_cheer_vel *= 0.95f;
    }
    crowd_cheer_amount += crowd_cheer_vel * time_step;
    crowd_cheer_amount = max(crowd_cheer_amount, 0.1f);
    if(audience_sound_handle != -1) {
        SetSoundGain(audience_sound_handle, crowd_cheer_amount * 2.0f);
        SetSoundPitch(audience_sound_handle, min(0.8f + crowd_cheer_amount * 0.5f, 1.2f));
    }
}
