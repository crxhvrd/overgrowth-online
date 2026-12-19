//-----------------------------------------------------------------------------
//           Name: gameplay/cheats.as
//    Description: Cheat runtime, run by gameplay.as:
//                 world (gravity; game speed is the engine's own key),
//                 peaceful enemies, knock out / kill / revive / heal,
//                 spawning, weapons, teleport, and the HUD reminder line.
//                 The player's own cheats (god mode, damage, speed, jump...)
//                 live in aschar.as (OtrTick), read from the same otr_* keys.
//                 Online the world is the host's (gravity, game speed,
//                 peaceful, spawning, knock out / revive, weapons); players
//                 get their own cheats only if the host allows it.
//-----------------------------------------------------------------------------

int cheat_countdown = 0;
float cheat_gravity = 1.0f;
bool cheat_gravity_set = false;
bool cheat_peaceful = false;
array<int> cheat_pacified;
string cheat_summary = "";

string cheat_status = "";

// ---- online ----------------------------------------------------------------------
// The host sends "ohl cheat <gravity> (#<character> <what it may use>)..." every 2 s.

array<int> cheat_chosen;          // host: the chosen players' characters (this session's)

int cheat_net_groups = 0;           // client: what the host allows us
float cheat_net_gravity = 1.0f;   // client: the host's gravity
float cheat_net_next = 0.0f;
int cheat_net_char = -1;          // client: our character, last told whether it may cheat
int cheat_net_told = -1;
float cheat_net_tell_next = 0.0f;

// The world: offline or on the host
bool CheatWorldAllowed() {
    return !MPClient();
}

// Our own cheats: offline, on the host, or what the host allows us
bool CheatAllowed(int group) {
    return !MPClient() || (cheat_net_groups & group) != 0;
}

bool CheatAnyAllowed() {
    return CheatAllowed(kCheatAll);
}

// Host: what a player may use
int CheatGroupsFor(int id) {
    int who = CfgInt("otr_mp_who", 0);
    bool may = who == 1 || (who == 2 && cheat_chosen.find(id) >= 0);
    return may ? CfgInt("otr_mp_groups", kCheatAll) & kCheatAll : 0;
}

void CheatNetSync() {
    if(MPHost() && the_time >= cheat_net_next) {
        cheat_net_next = the_time + (menu_open ? 0.3f : 2.0f);  // (the host is choosing who may cheat)
        string players = "";  // (a player it doesn't list yet: nothing)
        for(uint i = 0; i < mp_player_ids.length(); ++i) {
            players += " " + MPRef(mp_player_ids[i]) + " " + CheatGroupsFor(mp_player_ids[i]);
        }
        MPToClients("cheat " + cheat_gravity + players);
    }

    // Our character's own cheats (aschar.as OtrTick): blocked unless allowed
    int me = MPClient() ? mp_me : -1;
    int groups = me != -1 ? cheat_net_groups : kCheatAll;

    if(cheat_net_char != -1 && cheat_net_char != me && MovementObjectExists(cheat_net_char)) {
        CheatTellGroups(cheat_net_char, kCheatAll);  // offline again, or another character
    }

    if(me != -1 && MovementObjectExists(me) &&
            (me != cheat_net_char || groups != cheat_net_told || the_time >= cheat_net_tell_next)) {
        CheatTellGroups(me, groups);
        cheat_net_tell_next = the_time + 2.0f;  // a level reset gives it a fresh script
    }

    cheat_net_char = me != -1 && MovementObjectExists(me) ? me : -1;
    cheat_net_told = groups;
}

void CheatTellGroups(int id, int groups) {
    MovementObject@ char = ReadCharacterID(id);

    if(char.HasVar("otr_net_groups")) {
        char.Execute("otr_net_groups = " + groups + "; otr_read_countdown = 0;");
    }
}

// Client: the host's world and rules
void CheatReceive(const string &in message) {
    if(!MPClient() || message.length() < 10 || message.substr(0, 10) != "ohl cheat ") {
        return;
    }

    array<string> t = MPTokens(message);

    if(t.length() >= 3) {
        cheat_net_gravity = max(0.0f, min(3.0f, atof(t[2])));
        cheat_net_groups = 0;
        for(uint k = 3; k + 1 < t.length(); k += 2) {
            if(mp_me != -1 && MPId(t[k]) == mp_me) cheat_net_groups = atoi(t[k + 1]) & kCheatAll;
        }
    }
}

void CheatSay(const string &in text) {
    cheat_status = text;
}

// The player, or null without one
MovementObject@ CheatPlayer() {
    int id = HudPlayerId();

    if(id == -1) {
        return null;
    }

    return ReadCharacterID(id);
}

bool CheatIsEnemy(MovementObject@ char, MovementObject@ player) {
    if(char.controlled || char.static_char) {
        return false;
    }

    return player is null || !player.OnSameTeam(char);
}

// ---- every update ----------------------------------------------------------------

void CheatUpdate() {
    if(menu_open) {
        cheat_countdown = min(cheat_countdown, 2);  // its changes show at once
        if(cheat_net_next > the_time + 0.3f) cheat_net_next = the_time;
    }

    if(--cheat_countdown <= 0) {
        cheat_countdown = 15;
        cheat_gravity = MPClient() ? cheat_net_gravity : max(0.0f, min(3.0f, CfgFloat("otr_gravity", 1.0f)));
        cheat_peaceful = CheatWorldAllowed() && CfgBool("otr_peaceful", false);
        CheatPeace();
        CheatBuildSummary();
        CheatNetSync();
        CheatPublish();
    }

    // Gravity: characters at once; ragdolls and items from the next level load
    if(cheat_gravity != 1.0f) {
        physics.gravity_vector = vec3(0.0f, -9.8f * cheat_gravity, 0.0f);
        cheat_gravity_set = true;
    } else if(cheat_gravity_set) {
        physics.gravity_vector = vec3(0.0f, -9.8f, 0.0f);
        cheat_gravity_set = false;
    }

    CheatSpawnQueue();

    if(CheatAllowed(kCheatLooks)) {
        CheatKeepLook();
    }
}

// Enemies may not attack while "Peaceful" is on; given back when it goes off
void CheatPeace() {
    if(cheat_peaceful) {
        MovementObject@ player = CheatPlayer();

        for(int i = 0, len = GetNumCharacters(); i < len; ++i) {
            MovementObject@ char = ReadCharacter(i);

            if(CheatIsEnemy(char, player) && cheat_pacified.find(char.GetID()) < 0) {
                char.ReceiveScriptMessage("set_combat_allowed false");
                cheat_pacified.insertLast(char.GetID());
            }
        }
    } else if(cheat_pacified.length() > 0) {
        for(uint i = 0; i < cheat_pacified.length(); ++i) {
            if(MovementObjectExists(cheat_pacified[i]) && !ReadCharacterID(cheat_pacified[i]).controlled) {
                // Not the message: it would also send them straight at you
                ReadCharacterID(cheat_pacified[i]).Execute("combat_allowed = true;");
            }
        }

        cheat_pacified.resize(0);
    }
}

// What is on, for the HUD reminder
void CheatBuildSummary() {
    array<string> on;
    bool own = CheatAllowed(kCheatProtection);

    if(own && CfgBool("otr_god", false)) on.insertLast("God mode");
    if(own && CfgFloat("otr_regen", 0.0f) > 0.0f) on.insertLast("Regen");
    if(own && CfgBool("otr_no_bleed", false)) on.insertLast("No bleeding");
    if(own && CfgBool("otr_block", false)) on.insertLast("Unbreakable block");
    if(own && CfgBool("otr_no_fall", false)) on.insertLast("No fall damage");
    if(own && CfgBool("otr_no_disarm", false)) on.insertLast("No disarm");
    if(own) {
        CheatSummaryScale(@on, "Damage taken", "otr_damage_taken");
    }
    if(CheatAllowed(kCheatStrength)) {
        CheatSummaryScale(@on, "Damage", "otr_attack_damage");
        CheatSummaryScale(@on, "Attack speed", "otr_attack_speed");
        CheatSummaryScale(@on, "Knockback", "otr_knockback");
    }
    if(CheatAllowed(kCheatMovement)) {
        CheatSummaryScale(@on, "Speed", "otr_speed");
        CheatSummaryScale(@on, "Jump", "otr_jump");
    }
    if(cheat_peaceful) on.insertLast("Peaceful enemies");

    if(MPClient()) {
        if(abs(cheat_net_gravity - 1.0f) > 0.001f) on.insertLast("Gravity " + CheatX(cheat_net_gravity) + " (host)");
    } else {
        CheatSummaryScale(@on, "Game speed", "global_time_scale_mult");
        CheatSummaryScale(@on, "Gravity", "otr_gravity");
    }
    cheat_summary = join(on, "  |  ");
}

void CheatSummaryScale(array<string>@ on, const string &in label, const string &in key) {
    float value = CfgFloat(key, 1.0f);

    if(abs(value - 1.0f) > 0.001f) {
        on.insertLast(label + " " + CheatX(value));
    }
}

string CheatX(float value) {
    int tenths = int(value * 10.0f + 0.5f);
    return "" + (tenths / 10) + "." + (tenths % 10) + "x";
}

void CheatHudLine() {
    if(cheat_summary == "" || !CfgBool("otr_hud_line", true)) {
        return;
    }

    string text = "Cheats: " + cheat_summary;
    vec2 at(22.0f, hud_h - 70.0f * hud_scale - 62.0f - HudLineHeight(kHudFontSmall) * 1.4f);
    HudText("cheat", text, kHudFontSmall, at, kHudLeft, vec4(0.6f, 0.85f, 1.0f, 0.9f * hud_opacity));
}

// ---- you -------------------------------------------------------------------------

void CheatHealMe() {
    MovementObject@ player = CheatPlayer();

    if(player is null) {
        CheatSay("No player character here.");
        return;
    }

    player.Execute("Recover();");
    CheatSay("Healed.");
}

// ---- everyone ----------------------------------------------------------------------

void CheatKnockOutEnemies(bool kill) {
    MovementObject@ player = CheatPlayer();
    int n = 0;

    for(int i = 0, len = GetNumCharacters(); i < len; ++i) {
        MovementObject@ char = ReadCharacter(i);
        int ko = char.GetIntVar("knocked_out");

        if(!CheatIsEnemy(char, player) || ko == _dead || (!kill && ko != _awake)) {
            continue;
        }

        // The stock scripts' own calls (aschar TakeDamage, drikafall drowning)
        char.Execute(kill ? "SetKnockedOut(_dead); Ragdoll(_RGDL_INJURED);" : "SetKnockedOut(_unconscious); Ragdoll(_RGDL_LIMP);");
        ++n;
    }

    CheatSay((kill ? "Killed " : "Knocked out ") + n + (n == 1 ? " enemy." : " enemies."));
}

void CheatReviveAll() {
    int n = 0;

    for(int i = 0, len = GetNumCharacters(); i < len; ++i) {
        MovementObject@ char = ReadCharacter(i);

        if(char.static_char) {
            continue;
        }

        if(char.GetIntVar("knocked_out") != _awake) {
            ++n;
        }

        char.Execute("Recover();");  // stock: tutorial.as revive_all
    }

    CheatSay("Everyone healed; " + n + " back on their feet.");
}

// ---- weapons -----------------------------------------------------------------------

const array<string> kCheatWeaponPaths = {"Data/Items/rabbit_weapons/rabbit_knife.xml",
    "Data/Items/rabbit_weapons/rabbit_throwing_knife.xml", "Data/Items/DogWeapons/DogSword.xml", "Data/Items/Rapier.xml",
    "Data/Items/DogWeapons/DogSpear.xml", "Data/Items/staffbasic.xml", "Data/Items/DogWeapons/DogBroadSword.xml",
    "Data/Items/DogWeapons/DogHammer.xml", "Data/Items/rat_weapons/rat_machete.xml", "Data/Items/DogWeapons/DogGlaive.xml",
    "Data/Items/Bastard.xml", "Data/Items/MainGauche.xml"};

void CheatGiveWeapon(int index) {
    MovementObject@ player = CheatPlayer();

    if(player is null || index < 0 || index >= int(kCheatWeaponPaths.length())) {
        CheatSay("No player character here.");
        return;
    }

    int id = CreateObject(kCheatWeaponPaths[index], true);
    Object@ item = ReadObjectFromID(id);
    vec3 flat = camera.GetFlatFacing();

    // species 1 = wolf (aschar enum, not visible here): no hands
    if(HudWeaponOf(player) == -1 && player.GetIntVar("knocked_out") == _awake && player.GetIntVar("species") != 1) {
        item.SetTranslation(player.position);
        ReadObjectFromID(player.GetID()).AttachItem(item, _at_grip, false);
        CheatSay(kCheatWeaponNames[index] + " in your hand.");
    } else {
        item.SetTranslation(player.position + flat * 0.8f + vec3(0.0f, 0.5f, 0.0f));
        CheatSay(kCheatWeaponNames[index] + " dropped in front of you (hands full).");
    }
}

// ---- teleport -------------------------------------------------------------------------

array<vec3> cheat_saved_pos = {vec3(0.0f), vec3(0.0f), vec3(0.0f)};
array<bool> cheat_saved = {false, false, false};

void CheatMovePlayer(MovementObject@ player, const vec3 &in to) {
    player.Execute("this_mo.position = vec3(" + to.x + ", " + to.y + ", " + to.z + "); this_mo.velocity = vec3(0.0f);");
}

bool CheatCanMove(MovementObject@ player) {
    if(player is null) {
        CheatSay("No player character here.");
        return false;
    }

    if(player.GetIntVar("knocked_out") != _awake) {
        CheatSay("Not while you're down (Heal first).");
        return false;
    }

    return true;
}

void CheatTeleportLook() {
    MovementObject@ player = CheatPlayer();

    if(!CheatCanMove(player)) {
        return;
    }

    vec3 from = camera.GetPos();
    vec3 dir = camera.GetFacing();
    vec3 end = from + dir * 300.0f;
    vec3 hit = col.GetRayCollision(from, end);

    if(distance(hit, end) < 0.01f) {
        CheatSay("Nothing there to stand on.");
        return;
    }

    int dist = int(distance(player.position, hit));
    CheatMovePlayer(player, hit - dir * 0.6f + vec3(0.0f, 1.0f, 0.0f));
    CheatSay("Teleported " + dist + " m.");
}

void CheatSavePos(int slot) {
    MovementObject@ player = CheatPlayer();

    if(!CheatCanMove(player)) {
        return;
    }

    cheat_saved_pos[slot] = player.position;
    cheat_saved[slot] = true;
    CheatSay("Position " + (slot + 1) + " saved (this level only).");
}

void CheatLoadPos(int slot) {
    MovementObject@ player = CheatPlayer();

    if(!cheat_saved[slot]) {
        CheatSay("Position " + (slot + 1) + " is empty.");
        return;
    }

    if(CheatCanMove(player)) {
        CheatMovePlayer(player, cheat_saved_pos[slot] + vec3(0.0f, 0.1f, 0.0f));
        CheatSay("Back at position " + (slot + 1) + ".");
    }
}

// ---- spawning -------------------------------------------------------------------------

class CheatSpawn {
    vec3 pos;
    int species;
    bool enemy;
    int ai;
    int weapon;
}

class CheatSpawned {
    int id;
    bool enemy;
    int frames = 0;
    bool set_up = false;
    array<int> items;
}

array<CheatSpawn@> cheat_queue;
array<CheatSpawned@> cheat_spawned;
int cheat_queue_wait = 0;

void CheatSpawnGroup() {
    MovementObject@ player = CheatPlayer();
    int species = CfgInt("otr_sp_species", 0);
    bool enemy = CfgInt("otr_sp_side", 0) == 0;
    int ai = CfgInt("otr_sp_ai", 0);
    int weapon = CfgInt("otr_sp_weapon", 0);
    int count = max(1, min(10, CfgInt("otr_sp_count", 1)));
    vec3 flat = camera.GetFlatFacing();
    vec3 right(-flat.z, 0.0f, flat.x);
    vec3 base = (player !is null ? player.position : camera.GetPos()) + flat * 5.0f;

    if(!enemy && player !is null) {
        CheatJoinAllies(player);
    }

    for(int i = 0; i < count; ++i) {
        vec3 pos = base + right * (float(i) - float(count - 1) * 0.5f) * 1.6f;
        vec3 ground = col.GetRayCollision(pos + vec3(0.0f, 4.0f, 0.0f), pos - vec3(0.0f, 30.0f, 0.0f));

        if(distance(ground, pos - vec3(0.0f, 30.0f, 0.0f)) > 0.01f) {
            pos = ground;
        }

        CheatSpawn@ s = CheatSpawn();
        s.pos = pos + vec3(0.0f, 0.6f, 0.0f);
        s.species = SpawnPickSpecies(species - 1);
        s.enemy = enemy;
        s.ai = ai;
        s.weapon = weapon;
        cheat_queue.insertLast(s);
    }

    CheatSay("Spawning " + count + (enemy ? " enemies." : " allies."));
}

// Allies need a team to share: an empty player team becomes "otr_allies"
string cheat_ally_team = "otr_allies";

void CheatJoinAllies(MovementObject@ player) {
    Object@ obj = ReadObjectFromID(player.GetID());
    ScriptParams@ params = obj.GetScriptParams();
    string teams = params.HasParam("Teams") ? params.GetString("Teams") : "";

    if(teams == "") {
        params.SetString("Teams", "otr_allies");
        obj.UpdateScriptParams();
        teams = "otr_allies";
    }

    cheat_ally_team = teams;
}

// One at a time, a pause after the first: characters created during a cold
// asset load can go NaN
void CheatSpawnQueue() {
    if(cheat_queue_wait > 0) {
        --cheat_queue_wait;
    } else if(cheat_queue.length() > 0) {
        CheatSpawnOne(cheat_queue[0]);
        cheat_queue.removeAt(0);
        cheat_queue_wait = cheat_spawned.length() == 1 ? 40 : 4;
    }

    MovementObject@ player = CheatPlayer();

    for(int i = int(cheat_spawned.length()) - 1; i >= 0; --i) {
        CheatSpawned@ s = cheat_spawned[i];

        if(!MovementObjectExists(s.id)) {
            cheat_spawned.removeAt(i);
            continue;
        }

        if(s.set_up || ++s.frames < 20) {
            continue;
        }

        s.set_up = true;

        if(s.enemy && player !is null) {
            ReadCharacterID(s.id).ReceiveScriptMessage("notice " + player.GetID());
        }
    }
}

void CheatSpawnOne(CheatSpawn@ s) {
    uint variant = uint(rand()) % kSpawnVariants[s.species].length();
    int id = CreateObject("Data/Objects/spawn/" + kSpawnVariants[s.species][variant] + ".xml", true);
    Object@ obj = ReadObjectFromID(id);
    obj.SetTranslation(s.pos);
    ScriptParams@ params = obj.GetScriptParams();
    params.SetString("Teams", s.enemy ? "otr_enemies" : cheat_ally_team);
    params.SetInt("AI - Overhaul", s.ai == 1 ? 0 : 1);
    obj.UpdateScriptParams();

    CheatSpawned@ spawned = CheatSpawned();
    spawned.id = id;
    spawned.enemy = s.enemy;

    if(s.species != 4 && s.weapon > 0) {
        string path = SpawnWeaponPath(s.weapon, s.species);

        if(path != "") {
            int item_id = CreateObject(path, true);
            Object@ item = ReadObjectFromID(item_id);
            item.SetTranslation(s.pos);
            obj.AttachItem(item, _at_grip, false);
            spawned.items.insertLast(item_id);
        }
    }

    cheat_spawned.insertLast(spawned);
}

void CheatRemoveSpawned() {
    int n = 0;

    for(uint i = 0; i < cheat_spawned.length(); ++i) {
        CheatSpawned@ s = cheat_spawned[i];

        for(uint j = 0; j < s.items.length(); ++j) {
            if(ObjectExists(s.items[j])) {
                QueueDeleteObjectID(s.items[j]);
            }
        }

        if(ObjectExists(s.id)) {
            QueueDeleteObjectID(s.id);
            ++n;
        }
    }

    cheat_spawned.resize(0);
    cheat_queue.resize(0);
    CheatSay("Removed " + n + " spawned character" + (n == 1 ? "." : "s."));
}

// ---- skins ---------------------------------------------------------------------------

void CheatApplySkin(const string &in path, const string &in name) {
    MovementObject@ player = CheatPlayer();

    if(player is null) {
        CheatSay("No player character here.");
        return;
    }

    player.Execute("SwitchCharacter(\"" + path + "\");");  // stock: fixedattribute.as
    CheatSay("You are now: " + name + ".");
}

void CheatSaveColors(Object@ obj) {
    string saved = "";

    for(int i = 0, len = min(4, obj.GetNumPaletteColors()); i < len; ++i) {
        vec3 c = obj.GetPaletteColor(i);
        saved += (i > 0 ? ";" : "") + c.x + " " + c.y + " " + c.z;
    }

    SetConfigValueString("otr_skin_colors", saved);
}

void CheatLoadColors(Object@ obj) {
    if(!ConfigHasKey("otr_skin_colors") || GetConfigValueString("otr_skin_colors") == "") {
        return;
    }

    array<string>@ colors = GetConfigValueString("otr_skin_colors").split(";");

    for(int i = 0, len = min(int(colors.length()), obj.GetNumPaletteColors()); i < len; ++i) {
        array<string>@ parts = colors[i].split(" ");

        if(parts.length() == 3) {
            obj.SetPaletteColor(i, vec3(atof(parts[0]), atof(parts[1]), atof(parts[2])));
        }
    }
}

// "Keep in every level": once the level's player is up, switch it over
bool cheat_skin_checked = false;
float cheat_skin_wait = 0.0f;

void CheatKeepLook() {
    if(cheat_skin_checked || !CfgBool("otr_skin_keep", false) || EditorModeActive()) {
        return;
    }

    MovementObject@ player = CheatPlayer();

    if(player is null) {
        return;
    }

    cheat_skin_wait += time_step;

    if(cheat_skin_wait < 0.5f) {
        return;  // let the level's own setup finish
    }

    cheat_skin_checked = true;
    string path = ConfigHasKey("otr_skin_path") ? GetConfigValueString("otr_skin_path") : "";

    if(path == "") {
        return;
    }

    if(player.char_path != path) {
        player.Execute("SwitchCharacter(\"" + path + "\");");
    }

    CheatLoadColors(ReadObjectFromID(player.GetID()));
}

// ---- the Cheats screen (cheats_menu.as, in the level's script) -----------------------------

// Everything off; the spawn choices stay
void CheatResetAll() {
    SetConfigValueBool("otr_god", false);
    SetConfigValueBool("otr_no_bleed", false);
    SetConfigValueBool("otr_block", false);
    SetConfigValueBool("otr_no_fall", false);
    SetConfigValueBool("otr_no_disarm", false);
    SetConfigValueFloat("otr_regen", 0.0f);
    SetConfigValueFloat("otr_damage_taken", 1.0f);
    SetConfigValueFloat("otr_attack_damage", 1.0f);
    SetConfigValueFloat("otr_attack_speed", 1.0f);
    SetConfigValueFloat("otr_knockback", 1.0f);
    SetConfigValueFloat("otr_speed", 1.0f);
    SetConfigValueFloat("otr_jump", 1.0f);
    SetConfigValueBool("otr_peaceful", false);
    SetConfigValueFloat("global_time_scale_mult", 1.0f);
    SetConfigValueFloat("otr_gravity", 1.0f);
    SetConfigValueBool("otr_hud_line", true);
    cheat_countdown = 0;
    CheatSay("All cheats are off.");
}

// What the screen needs to know
void CheatPublish() {
    StorageSetInt32("cheats_allowed", CheatAnyAllowed() ? 1 : 0);  // (the pause menu's button)
    StorageSetInt32("cheat_groups", MPClient() ? cheat_net_groups : kCheatAll);
    StorageSetInt32("cheat_player", HudPlayerId());
    StorageSetString("cheat_status", cheat_status);
    string players = "";  // "<character> <1: chosen> <name>" on each line
    if(MPHost()) {
        for(uint i = 0; i < mp_player_ids.length(); ++i) {
            int id = mp_player_ids[i];
            if(id == mp_me) continue;
            players += (players == "" ? "" : "\n") + id + " " + (cheat_chosen.find(id) >= 0 ? 1 : 0) + " " + MPPlayerName(id);
        }
    }
    StorageSetString("cheat_players", players);
}

// "cheat_do <what> [number]": a button of the screen. A guest's only as far as the host allows
void CheatDo(const string &in message) {
    array<string> t = MPTokens(message);
    if(t.length() < 2) return;
    string what = t[1];
    int number = t.length() > 2 ? atoi(t[2]) : 0;

    if(what == "opened") {
        cheat_status = "";
        } else if(what == "closed") {
        SaveConfig();
        NotifyBrains();
    } else if(what == "reset") {
        CheatResetAll();
    } else if(CheatAllowed(kCheatProtection) && what == "heal") {
        CheatHealMe();
    } else if(CheatAllowed(kCheatLooks) && what == "skin") {
        int species = max(0, min(int(kSkinSpecies.length()) - 1, CfgInt("otr_skin_species", 0)));
        int index = max(0, min(int(kSkins[species].length()) - 1, number));
        string path = SkinPath(species, index);
        SetConfigValueString("otr_skin_path", path);
        SetConfigValueString("otr_skin_colors", "");
        CheatApplySkin(path, SkinName(species, index));
    } else if(CheatAllowed(kCheatLooks) && (what == "random_colours" || what == "save_colours")) {
        MovementObject@ player = CheatPlayer();
        if(player !is null) {
            if(what == "random_colours") player.Execute("RandomizeColors();");
            CheatSaveColors(ReadObjectFromID(player.GetID()));
        }
    } else if(CheatAllowed(kCheatMovement) && what == "teleport") {
        CheatTeleportLook();
    } else if(CheatAllowed(kCheatMovement) && (what == "save" || what == "load")) {
        int slot = max(0, min(int(cheat_saved.length()) - 1, number));
        if(what == "save") CheatSavePos(slot);
        else CheatLoadPos(slot);
    } else if(MPHost() && what == "choose") {
        int at = cheat_chosen.find(number);
        if(at >= 0) cheat_chosen.removeAt(at);
        else cheat_chosen.insertLast(number);
    } else if(CheatWorldAllowed()) {
        if(what == "weapon") CheatGiveWeapon(number);
        else if(what == "knock_out") CheatKnockOutEnemies(false);
        else if(what == "kill") CheatKnockOutEnemies(true);
        else if(what == "revive") CheatReviveAll();
        else if(what == "spawn") CheatSpawnGroup();
        else if(what == "remove") CheatRemoveSpawned();
    }

    CheatPublish();
}
