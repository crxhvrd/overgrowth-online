#include "arena/weapons.as"
// AIO testkit arena: spawns two NPC teams, makes them fight in rounds and
// logs the results as "[AIO-TEST]" lines. Development only, never shipped.
//
// Config keys (test write dir config.txt):
//   aio_test_plan     name of a plan below (default "mixed")
//   aio_test_repeats  times each matchup is fought (default 2)
//   aio_test_round_s  round time limit in seconds (default 60)

const float kSpawnDelay = 1.0f;
const float kNoticeDelay = 0.6f;
const float kBetweenRounds = 1.5f;

array<string> matchups;   // "red specs|blue specs", specs comma separated
int repeats = 2;
float round_limit = 60.0f;

int matchup_index = 0;
int repeat_index = 0;
int round_number = 0;
int state = 0;            // 0 waiting, 1 spawned, 2 fighting, 3 cleanup, 4 done
float state_time = 0.0f;
array<int> red_ids;
array<int> blue_ids;
array<int> spawned_ids;
int red_wins = 0;
int blue_wins = 0;
int draws = 0;

void Init(string level_name) {
}

vec3 spawn_center;  // where the two teams face off (plans may move it)
vec3 red_offset = vec3(-5.0f, 0.0f, 0.0f);
vec3 blue_offset = vec3(5.0f, 0.0f, 0.0f);

void BuildPlan(string plan) {
    matchups.resize(0);

    if(plan.findFirst("|") >= 0) {  // the matchups themselves, ";" between them
        array<string>@ given = plan.split(";");
        for(uint i = 0; i < given.length(); ++i) matchups.push_back(given[i]);
    } else if(plan == "jumpkick") {
        matchups.push_back("rabbit|rabbit");
        matchups.push_back("rabbit,rabbit|rabbit,rabbit");
        matchups.push_back("cat|rabbit");
    } else if(plan == "throw") {
        matchups.push_back("rabbit:knife+knife|rabbit");
        matchups.push_back("cat:knife+knife|rabbit,rabbit");
        matchups.push_back("rabbit:spear|rabbit");
    } else if(plan == "group") {
        matchups.push_back("rabbit,rabbit,rabbit|rabbit,rabbit,rabbit");
        matchups.push_back("rabbit,rabbit,rabbit|rabbit:sword");
        matchups.push_back("rabbit,rabbit,rabbit|dog");
    } else if(plan == "parkour") {
        matchups.push_back("rabbit|rabbit@camper@vanilla");
        matchups.push_back("rabbit,rabbit|rabbit@camper@vanilla");
    } else if(plan == "walls") {
        spawn_center = vec3(0.0f, 0.0f, 7.5f);  // red pinned 1.5 m from the 4 m wall
        red_offset = vec3(0.0f, 0.0f, 1.0f);
        blue_offset = vec3(0.0f, 0.0f, -3.5f);
        matchups.push_back("rabbit|rabbit@vanilla");
        matchups.push_back("rabbit|rabbit");
    } else if(plan == "terrain") {
        spawn_center = vec3(8.0f, 0.0f, -5.0f);  // beside the stepped platforms
        matchups.push_back("rabbit|rabbit@vanilla");
        matchups.push_back("rabbit,rabbit|rabbit@vanilla");
        matchups.push_back("rabbit|rabbit");
    } else if(plan == "air") {
        matchups.push_back("rabbit|rabbit@jumper@vanilla");
        matchups.push_back("rabbit|rabbit@jumper");
        matchups.push_back("rabbit,rabbit|rabbit@jumper@vanilla");
    } else if(plan == "chase") {
        matchups.push_back("rabbit|rabbit@afraid@vanilla");
        matchups.push_back("rabbit|rabbit@afraid");
        matchups.push_back("cat|rabbit@afraid@vanilla");
    } else if(plan == "battle") {
        // team tactics: majority, outnumbered and even fights, and the same
        // matchups against fighters without team tactics (@noteam)
        matchups.push_back("rabbit,rabbit,rabbit,rabbit,rabbit|rabbit,rabbit,rabbit");
        matchups.push_back("rabbit,rabbit|rabbit,rabbit,rabbit,rabbit");
        matchups.push_back("rabbit,rabbit,rabbit,rabbit|rabbit,rabbit,rabbit,rabbit");
        matchups.push_back("rabbit,rabbit,rabbit,rabbit|rabbit@noteam,rabbit@noteam,rabbit@noteam,rabbit@noteam");
        matchups.push_back("rabbit,rabbit,rabbit|rabbit@noteam,rabbit@noteam,rabbit@noteam,rabbit@noteam,rabbit@noteam");
        matchups.push_back("rabbit,rabbit,rabbit,rabbit,rabbit|rabbit@noteam,rabbit@noteam,rabbit@noteam");
        matchups.push_back("rabbit,rabbit,rabbit,dog|rabbit,rabbit,rabbit:sword,rabbit:knife+knife");
    } else if(plan == "teamab") {
        // A/B: team tactics (T) vs the same fighters without (N), each cell
        // mirrored across the arena. Compare T3-vs-N4 wins with N3-vs-T4 wins.
        string t3 = "rabbit,rabbit,rabbit";
        string t4 = "rabbit,rabbit,rabbit,rabbit";
        string n3 = "rabbit@noteam,rabbit@noteam,rabbit@noteam";
        string n4 = "rabbit@noteam,rabbit@noteam,rabbit@noteam,rabbit@noteam";
        matchups.push_back(t4 + "|" + n4);
        matchups.push_back(n4 + "|" + t4);
        matchups.push_back(t3 + "|" + n4);
        matchups.push_back(n4 + "|" + t3);
        matchups.push_back(n3 + "|" + t4);
        matchups.push_back(t4 + "|" + n3);
    } else if(plan == "vsvanilla") {
        // the mod (all features) vs the stock game AI in group fights, each
        // cell mirrored across the arena; mod wears blue, vanilla red
        string m3 = "rabbit,rabbit,rabbit";
        string m4 = "rabbit,rabbit,rabbit,rabbit";
        string v3 = "rabbit@vanilla,rabbit@vanilla,rabbit@vanilla";
        string v4 = "rabbit@vanilla,rabbit@vanilla,rabbit@vanilla,rabbit@vanilla";
        matchups.push_back(m4 + "|" + v4);
        matchups.push_back(v4 + "|" + m4);
        matchups.push_back(m3 + "|" + v4);
        matchups.push_back(v4 + "|" + m3);
        matchups.push_back(v3 + "|" + m4);
        matchups.push_back(m4 + "|" + v3);
    } else if(plan == "smoke") {
        matchups.push_back("rabbit|rabbit");
    } else {
        matchups.push_back("rabbit|rabbit");
        matchups.push_back("rabbit,rabbit|rabbit,rabbit");
        matchups.push_back("rabbit:knife+knife|rabbit");
        matchups.push_back("cat:knife+knife|rabbit");
        matchups.push_back("rabbit:sword|rabbit:spear");
        matchups.push_back("rabbit,rabbit,rabbit|wolf");
        matchups.push_back("rabbit,rabbit|dog:big_sword");
        matchups.push_back("rat:knife|rabbit");
    }
}

string ActorPath(string species) {
    return "Data/Objects/aio_testkit/" + species + ".xml";
}

string WeaponPath(string weapon) {
    if(weapon == "knife") return "Data/Items/DogWeapons/DogKnife.xml";
    if(weapon == "sword") return "Data/Items/DogWeapons/DogSword.xml";
    if(weapon == "big_sword") return "Data/Items/DogWeapons/DogBroadSword.xml";
    if(weapon == "spear") return "Data/Items/DogWeapons/DogSpear.xml";
    if(weapon == "staff") return "Data/Items/staffbasic.xml";
    for(uint i = 0; i < kArenaWeapons.length(); ++i) if(kArenaWeapons[i][0] == weapon) return kArenaWeapons[i][2];
    return "";
}

// spec = species[@flag...][:primary[+sheathed]]; flags: afraid (flees on
// sight), vanilla (stock AI), noteam (no team tactics)
string SpeciesOf(string spec) {
    int colon = spec.findFirst(":");
    string head = colon >= 0 ? spec.substr(0, colon) : spec;
    int at = head.findFirst("@");
    return at >= 0 ? head.substr(0, at) : head;
}

bool HasFlag(string spec, string flag) {
    int colon = spec.findFirst(":");
    string head = colon >= 0 ? spec.substr(0, colon) : spec;
    return head.findFirst("@" + flag) >= 0;
}

int SpawnFighter(string spec, string team, vec3 pos) {
    string species = SpeciesOf(spec);
    string primary = "";
    string sheathed = "";
    int colon = spec.findFirst(":");

    if(colon >= 0) {
        string weapons = spec.substr(colon + 1);
        int plus = weapons.findFirst("+");

        if(plus >= 0) {
            primary = weapons.substr(0, plus);
            sheathed = weapons.substr(plus + 1);
        } else {
            primary = weapons;
        }
    }

    if(HasFlag(spec, "camper")) {
        pos = vec3(-12.0f, 1.1f, -12.0f);  // on top of the 2.6 m block with no way up
    }

    int id = CreateObject(ActorPath(species), true);
    spawned_ids.push_back(id);
    Object@ obj = ReadObjectFromID(id);
    obj.SetTranslation(pos);
    ScriptParams@ params = obj.GetScriptParams();
    params.SetString("Teams", team);
    params.SetFloat("Aggression", 0.6f);
    params.SetFloat("Block Skill", 0.6f);
    params.SetFloat("Block Follow-up", 0.5f);
    params.SetFloat("Ground Aggression", 0.6f);

    if(ConfigHasKey("aio_test_overhaul")) {
        params.SetInt("AI - Overhaul", GetConfigValueInt("aio_test_overhaul"));
    }

    if(HasFlag(spec, "vanilla")) {
        params.SetInt("AI - Overhaul", 0);
    }

    if(ConfigHasKey("aio_test_shields")) {
        params.SetInt("Knockout Shield", GetConfigValueInt("aio_test_shields"));
    }

    if(HasFlag(spec, "turtle")) {  // a patient player: waits, blocks nearly everything, counters
        params.SetFloat("Aggression", 0.1f);
        params.SetFloat("Block Skill", 0.95f);
        params.SetFloat("Block Follow-up", 1.0f);
    }

    if(HasFlag(spec, "noteam")) {
        params.SetInt("AI - Team Tactics", 0);
    }

    if(HasFlag(spec, "afraid")) {
        params.SetInt("Fear - Always Afraid On Sight", 1);
    }

    if(HasFlag(spec, "camper")) {
        params.SetInt("Stick To Nav Mesh", 1);  // stays up there
    }

    if(HasFlag(spec, "jumper")) {
        jumper_ids.push_back(id);
        jumper_next.push_back(the_time + 1.0f);
    }

    obj.UpdateScriptParams();
    Log(warning, "[AIO-TEST] spawned id=" + id + " species=" + species + " pos_after_set=" + VecStr(ReadCharacterID(id).position));

    if(primary != "") {
        int item_id = CreateObject(WeaponPath(primary), true);
        spawned_ids.push_back(item_id);
        Object@ item = ReadObjectFromID(item_id);
        item.SetTranslation(pos);
        obj.AttachItem(item, _at_grip, false);
    }

    if(sheathed != "") {
        int item_id = CreateObject(WeaponPath(sheathed), true);
        spawned_ids.push_back(item_id);
        Object@ item = ReadObjectFromID(item_id);
        item.SetTranslation(pos);
        obj.AttachItem(item, _at_sheathe, false);
    }

    return id;
}

// Clothing colours so the teams are easy to tell apart: by AI when one side
// runs the stock AI (mod blue, vanilla red), else by team
const vec3 kRedCloth = vec3(0.85f, 0.07f, 0.05f);
const vec3 kBlueCloth = vec3(0.06f, 0.22f, 0.95f);
array<int> paint_ids;
array<vec3> paint_colors;

void SpawnTeam(string specs, string team, vec3 offset, array<int>@ ids, vec3 cloth) {
    array<string>@ list = specs.split(",");

    for(uint i = 0; i < list.length(); ++i) {
        float z = (float(i) - (list.length() - 1) * 0.5f) * 2.5f;
        int id = SpawnFighter(list[i], team, vec3(spawn_center.x + offset.x, -1.5f, spawn_center.z + offset.z + z));
        ids.push_back(id);
        paint_ids.push_back(id);
        paint_colors.push_back(cloth);
    }
}

// Park the (neutral, both-teams) player on the 4 m box looking down at the
// fight, so the game window shows it
void PlaceSpectator() {
    for(int i = 0, len = GetNumCharacters(); i < len; ++i) {
        MovementObject@ char = ReadCharacter(i);

        if(char.controlled) {
            char.Execute("this_mo.position = vec3(0.0f, 2.5f, 12.0f); this_mo.velocity = vec3(0.0f); " +
                "this_mo.SetRotationFromFacing(vec3(0.0f, 0.0f, -1.0f)); " +
                "target_rotation = 0.0f; target_rotation2 = -28.0f; cam_rotation = 0.0f; cam_rotation2 = -28.0f;");
        }
    }
}

// Runs inside each character's own script, which knows its cloth channels
void PaintTeams() {
    // (a character's first 5 s it may not throw anyone: these have just been made, a level's are older)
    for(uint i = 0; i < seen.length(); ++i) {
        if(MovementObjectExists(seen[i].id)) ReadCharacterID(seen[i].id).Execute("last_throw_attempt_time = -10.0f;");
    }
    // "@old": the Insane AI without what was added since (aio_test_old, read with its settings)
    for(uint i = 0; i < seen.length(); ++i) {
        int off = seen[i].spec.findFirst("@off=");
        if(off >= 0 && MovementObjectExists(seen[i].id)) {
            string key = seen[i].spec.substr(off + 5);
            int stop = key.findFirst("@");
            if(stop < 0) stop = key.findFirst(":");
            if(stop >= 0) key = key.substr(0, stop);
            ReadCharacterID(seen[i].id).Execute("aio_test_off = \"" + key + "\"; aio_settings_next = 0.0f;");
        }
        int skill = seen[i].spec.findFirst("@skill=");  // "@skill=035": three digits, 0 to 100
        if(skill >= 0 && MovementObjectExists(seen[i].id)) {
            ReadCharacterID(seen[i].id).Execute("aio_test_skill = " + 0.01f * atoi(seen[i].spec.substr(skill + 7, 3)) + "f; aio_settings_next = 0.0f;");
        }
        if(seen[i].old && MovementObjectExists(seen[i].id)) ReadCharacterID(seen[i].id).Execute("aio_test_old = true; aio_settings_next = 0.0f;");
    }
    for(uint i = 0; i < paint_ids.length(); ++i) {
        if(!MovementObjectExists(paint_ids[i])) {
            continue;
        }

        vec3 c = paint_colors[i];
        ReadCharacterID(paint_ids[i]).Execute("for(int i = 0; i < 4; ++i) { if(character_getter.GetChannel(i) == \"cloth\") { " +
            "ReadObjectFromID(this_mo.GetID()).SetPaletteColor(i, vec3(" + c.x + ", " + c.y + ", " + c.z + ")); } }");
    }
}

void StartRound() {
    red_ids.resize(0);
    blue_ids.resize(0);
    spawned_ids.resize(0);
    loose_ids.resize(0);
    ko_logged.resize(0);
    jumper_ids.resize(0);
    jumper_next.resize(0);
    array<string>@ sides = matchups[matchup_index].split("|");
    paint_ids.resize(0);
    paint_colors.resize(0);
    vec3 red_cloth = kRedCloth;
    vec3 blue_cloth = kBlueCloth;

    if(sides[1].findFirst("vanilla") >= 0 && sides[0].findFirst("vanilla") < 0) {
        red_cloth = kBlueCloth;  // the mod side wears blue
        blue_cloth = kRedCloth;
    }

    PlaceSpectator();
    SpawnTeam(sides[0], "red", red_offset, red_ids, red_cloth);
    SpawnTeam(sides[1], "blue", blue_offset, blue_ids, blue_cloth);
    seen.resize(0);
    WatchStart(sides[0], red_ids);
    WatchStart(sides[1], blue_ids);
    if(ConfigHasKey("aio_test_loose")) {
        array<string>@ loose = GetConfigValueString("aio_test_loose").split(",");
        for(uint i = 0; i < loose.length(); ++i) {
            string path = WeaponPath(loose[i]);
            if(path == "") continue;
            int item_id = CreateObject(path, true);
            spawned_ids.push_back(item_id);
            loose_ids.push_back(item_id);
            ReadObjectFromID(item_id).SetTranslation(vec3(spawn_center.x, -1.2f, spawn_center.z + (i % 2 == 0 ? 3.0f : -3.0f)));
            ReadItemID(item_id).ActivatePhysics();
        }
    }

    ++round_number;
    diag_frames = 8;
    Log(warning, "[AIO-TEST] round_start n=" + round_number + " matchup=" + matchups[matchup_index] + " red=" + IdList(red_ids) + " blue=" + IdList(blue_ids));
}

string IdList(array<int>@ ids) {
    string s;

    for(uint i = 0; i < ids.length(); ++i) {
        s += (i == 0 ? "" : ",") + ids[i];
    }

    return s;
}

array<int> loose_ids;

void WatchLoose() {
    for(int i = int(loose_ids.length()) - 1; i >= 0; --i) {
        if(!ObjectExists(loose_ids[i])) { loose_ids.removeAt(i); continue; }
        ItemObject@ item = ReadItemID(loose_ids[i]);
        if(!item.IsHeld()) continue;
        int holder = item.HeldByWhom();
        Seen@ w = SeenOf(holder);
        Log(warning, "[AIO-TEST] picked item=" + loose_ids[i] + " by=" + holder + " insane=" + (w !is null && w.insane ? 1 : 0) + " old=" + (w !is null && w.old ? 1 : 0) + " t=" + (the_time - state_time));
        loose_ids.removeAt(i);
    }
}

void NoticeEachOther() {
    for(uint i = 0; i < red_ids.length(); ++i) {
        for(uint j = 0; j < blue_ids.length(); ++j) {
            if(MovementObjectExists(red_ids[i]) && MovementObjectExists(blue_ids[j])) {
                ReadCharacterID(red_ids[i]).ReceiveScriptMessage("notice " + blue_ids[j]);
                ReadCharacterID(blue_ids[j]).ReceiveScriptMessage("notice " + red_ids[i]);
            }
        }
    }
}

// Log where and how each fighter goes down (once per fighter per round)
array<int> ko_logged;

void WatchKnockouts() {
    for(uint i = 0; i < spawned_ids.length(); ++i) {
        int id = spawned_ids[i];

        if(!MovementObjectExists(id) || ko_logged.find(id) >= 0) {
            continue;
        }

        MovementObject@ char = ReadCharacterID(id);

        if(char.GetIntVar("knocked_out") != 0) {
            ko_logged.push_back(id);
            Log(warning, "[AIO-TEST] ko id=" + id + " pos=" + VecStr(char.position) + " vel=" + VecStr(char.velocity) +
                " fell=" + (char.position.y < -6.0f) + " t=" + (the_time - state_time));
        }
    }
}

// "@jumper" fighters keep jumping around their opponent, like a player who
// bunny-hops in a fight: half the jumps toward the nearest enemy, half anywhere
array<int> jumper_ids;
array<float> jumper_next;

void UpdateJumpers() {
    for(uint i = 0; i < jumper_ids.length(); ++i) {
        int id = jumper_ids[i];

        if(!MovementObjectExists(id) || the_time < jumper_next[i]) {
            continue;
        }

        MovementObject@ char = ReadCharacterID(id);

        if(!char.GetBoolVar("on_ground") || char.GetIntVar("knocked_out") != 0 || char.GetIntVar("state") != 0) {
            continue;
        }

        jumper_next[i] = the_time + RangedRandomFloat(0.9f, 1.6f);
        float angle = RangedRandomFloat(0.0f, 6.2832f);
        array<int>@ enemies = @red_ids;

        if(red_ids.find(id) >= 0) {
            @enemies = @blue_ids;
        }

        for(uint j = 0; j < enemies.length(); ++j) {
            if(rand() % 2 == 0 && MovementObjectExists(enemies[j])) {
                vec3 to = ReadCharacterID(enemies[j]).position - char.position;
                angle = atan2(to.z, to.x) + RangedRandomFloat(-0.8f, 0.8f);
                break;
            }
        }

        float speed = RangedRandomFloat(2.5f, 5.5f);
        char.Execute("has_jump_target = true; jump_target_vel = vec3(" + (cos(angle) * speed) + ", 5.0, " + (sin(angle) * speed) + ");");
    }
}

int CountAwake(array<int>@ ids) {
    int n = 0;

    for(uint i = 0; i < ids.length(); ++i) {
        if(MovementObjectExists(ids[i]) && ReadCharacterID(ids[i]).GetIntVar("knocked_out") == 0) {
            ++n;
        }
    }

    return n;
}

// What each fighter does with its time, and how its attacks end
class Seen {
    int id; string spec; int last_state = 0; float attack_at = -10.0f; int attack_foe = -1; int attack_target = -1;
    int samples = 0, near = 0, near_idle = 0, far = 0, down = 0, attacking = 0, air = 0, reeling = 0;
    int attacks = 0, landed = 0, punished = 0, knocked = 0; float dist = 0.0f; float first = -1.0f;
    bool insane = false, old = false;
    // Real contact: health, guard cap or a shield lost within 0.9 s of a foe's attack on it
    float life = -1.0f; int hits = 0, air_attacks = 0, air_hits = 0, fell = 0; float dealt = 0.0f;
    bool attack_air = false, attack_open = false; int last_hit_by = -1; float regen = 0.0f;
}

float LifeOf(MovementObject@ c) {
    return max(0.0f, c.GetFloatVar("temp_health")) + c.GetIntVar("ko_shield") + min(0.0f, c.GetFloatVar("blood_health") - 1.0f);
}
array<Seen@> seen;
float sample_next = 0.0f;

void WatchStart(const string &in specs, array<int>@ ids) {
    array<string>@ list = specs.split(",");
    for(uint i = 0; i < ids.length(); ++i) {
        Seen w; w.id = ids[i]; w.spec = list[i]; w.insane = list[i].findFirst("@vanilla") < 0; w.old = list[i].findFirst("@old") >= 0; seen.push_back(w);
    }
}

Seen@ SeenOf(int id) {
    for(uint i = 0; i < seen.length(); ++i) if(seen[i].id == id) return seen[i];
    return null;
}

void Watch() {
    bool sample = the_time >= sample_next;
    if(sample) sample_next = the_time + 0.1f;
    for(uint i = 0; i < seen.length(); ++i) {
        Seen@ w = seen[i];
        if(!MovementObjectExists(w.id)) continue;
        MovementObject@ c = ReadCharacterID(w.id);
        bool red = red_ids.find(w.id) >= 0;
        float life = LifeOf(c);
        if(w.life >= 0.0f) {
            if(life > w.life) w.regen += life - w.life;
            if(life < w.life - 0.02f) {
                Seen@ by = null;
                for(uint j = 0; j < seen.length(); ++j) {  // the latest attack on it, or one that was closest
                    if((red_ids.find(seen[j].id) >= 0) == red || the_time - seen[j].attack_at > 0.9f || seen[j].attack_target != w.id) continue;
                    if(by is null || seen[j].attack_at > by.attack_at) @by = seen[j];
                }
                if(by !is null) {
                    by.dealt += w.life - life;
                    if(by.attack_open) { ++by.hits; if(by.attack_air) ++by.air_hits; by.attack_open = false; }
                }
            }
        }
        w.life = life;
        if(c.GetIntVar("knocked_out") != 0) continue;
        int st = c.GetIntVar("state");
        float best = 999.0f; int foe = -1;
        for(uint j = 0; j < seen.length(); ++j) {
            if((red_ids.find(seen[j].id) >= 0) == red || !MovementObjectExists(seen[j].id)) continue;
            MovementObject@ e = ReadCharacterID(seen[j].id);
            if(e.GetIntVar("knocked_out") != 0) continue;
            float d = distance(e.position, c.position);
            if(d < best) { best = d; foe = seen[j].id; }
        }
        if(st != w.last_state) {
            if(st == 2) { ++w.attacks; w.attack_at = the_time; w.attack_foe = foe; w.attack_target = c.GetIntVar("target_id"); w.attack_open = true;
                w.attack_air = !c.GetBoolVar("on_ground"); if(w.attack_air) ++w.air_attacks; if(w.first < 0.0f) w.first = the_time - state_time; }
            if(st == 3 || st == 4) {  // hit: who was attacking it?
                if(st == 4) ++w.knocked;
                for(uint j = 0; j < seen.length(); ++j) {
                    if((red_ids.find(seen[j].id) >= 0) != red && seen[j].attack_foe == w.id && the_time - seen[j].attack_at < 0.9f) {
                        ++seen[j].landed; seen[j].attack_foe = -1;
                        if(the_time - w.attack_at < 0.9f) ++w.punished;  // hit out of its own attack
                        break;
                    }
                }
            }
            if(st == 4 && w.last_state == 2 && w.attack_air) {  // out of its own flying attack, nobody near striking
                bool struck = false;
                for(uint j = 0; j < seen.length(); ++j) {
                    if((red_ids.find(seen[j].id) >= 0) != red && the_time - seen[j].attack_at < 0.7f) struck = true;
                }
                if(!struck) ++w.fell;
            }
            w.last_state = st;
        }
        if(!sample || foe == -1) continue;
        ++w.samples; w.dist += best;
        if(st == 4 || st == 1) ++w.down; else if(st == 3) ++w.reeling; else if(st == 2) ++w.attacking;
        if(!c.GetBoolVar("on_ground") && st == 0) ++w.air;
        if(st == 0 && c.GetBoolVar("on_ground")) {
            if(best > 4.5f) ++w.far;
            else { ++w.near; vec3 v = c.velocity; v.y = 0.0f; if(length(v) < 0.6f) ++w.near_idle; }
        }
    }
}

void WatchEnd() {
    for(uint i = 0; i < seen.length(); ++i) {
        Seen@ w = seen[i];
        Log(warning, "[AIO-TEST] fighter n=" + round_number + " insane=" + (w.insane ? 1 : 0) + " old=" + (w.old ? 1 : 0) + " spec=" + w.spec + " hits=" + w.hits + " dealt=" + w.dealt + " regen=" + w.regen +
            " air_attacks=" + w.air_attacks + " air_hits=" + w.air_hits + " fell=" + w.fell + " samples=" + w.samples + " near=" + w.near +
            " near_idle=" + w.near_idle + " far=" + w.far + " down=" + w.down + " reeling=" + w.reeling + " attacking=" + w.attacking + " air=" + w.air +
            " attacks=" + w.attacks + " landed=" + w.landed + " punished=" + w.punished + " knocked=" + w.knocked + " first=" + w.first +
            " dist=" + (w.samples > 0 ? w.dist / w.samples : 0.0f));
    }
    seen.resize(0);
}

void EndRound(string reason) {
    WatchEnd();
    int red = CountAwake(red_ids);
    int blue = CountAwake(blue_ids);
    string winner = "draw";

    if(red > 0 && blue == 0) {
        winner = "red";
        ++red_wins;
    } else if(blue > 0 && red == 0) {
        winner = "blue";
        ++blue_wins;
    } else {
        ++draws;
    }

    if(nan_this_round) {
        reason = "nan";
        nan_this_round = false;
    }

    Log(warning, "[AIO-TEST] round_end n=" + round_number + " matchup=" + matchups[matchup_index] + " winner=" + winner + " reason=" + reason + " time=" + (the_time - state_time) + " red_awake=" + red + " blue_awake=" + blue);

    for(uint i = 0; i < spawned_ids.length(); ++i) {
        if(ObjectExists(spawned_ids[i])) {
            QueueDeleteObjectID(spawned_ids[i]);
        }
    }

    spawned_ids.resize(0);
}

bool NextMatchup() {
    ++repeat_index;

    if(repeat_index >= repeats) {
        repeat_index = 0;
        ++matchup_index;
    }

    return matchup_index < int(matchups.length());
}

string VecStr(vec3 v) {
    return "(" + v.x + "," + v.y + "," + v.z + ")";
}

int diag_frames = 0;

// Log the first frames of every round's fighters (positions, NaN watch)
void Diagnostics() {
    if(diag_frames <= 0) {
        return;
    }

    --diag_frames;

    for(uint i = 0; i < spawned_ids.length(); ++i) {
        if(MovementObjectExists(spawned_ids[i])) {
            MovementObject@ char = ReadCharacterID(spawned_ids[i]);
            Log(warning, "[AIO-TEST] diag id=" + spawned_ids[i] + " frame=" + (8 - diag_frames) + " pos=" + VecStr(char.position) + " vel=" + VecStr(char.velocity));
        }
    }
}

int nan_total = 0;
bool nan_this_round = false;

// A fighter whose position went NaN would crash the renderer: log and remove it
void NanGuard() {
    for(uint i = 0; i < spawned_ids.length(); ++i) {
        int id = spawned_ids[i];

        if(MovementObjectExists(id)) {
            vec3 p = ReadCharacterID(id).position;

            if(p != p) {
                ++nan_total;
                nan_this_round = true;
                Log(warning, "[AIO-TEST] nan id=" + id + " state=" + state + " t=" + (the_time - state_time));
                QueueDeleteObjectID(id);
                spawned_ids.removeAt(i);
                --i;
            }
        }
    }
}

// Spawn every species in the plan once, far away, so the first round does
// not load character assets mid-frame (levels preload theirs)
array<int> warmup_ids;

void StartWarmup() {
    array<string> species_seen;

    for(uint m = 0; m < matchups.length(); ++m) {
        array<string>@ sides = matchups[m].split("|");

        for(uint s = 0; s < sides.length(); ++s) {
            array<string>@ specs = sides[s].split(",");

            for(uint k = 0; k < specs.length(); ++k) {
                string species = SpeciesOf(specs[k]);

                if(species_seen.find(species) < 0) {
                    species_seen.push_back(species);
                }
            }
        }
    }

    for(uint i = 0; i < species_seen.length(); ++i) {
        int id = CreateObject(ActorPath(species_seen[i]), true);
        ReadObjectFromID(id).SetTranslation(vec3(-24.0f + i * 3.0f, -1.5f, -24.0f));
        ScriptParams@ params = ReadObjectFromID(id).GetScriptParams();
        params.SetString("Teams", "spectator");
        params.SetInt("Static", 1);
        ReadObjectFromID(id).UpdateScriptParams();
        warmup_ids.push_back(id);
    }

    Log(warning, "[AIO-TEST] warmup species=" + species_seen.length());
}

void EndWarmup() {
    for(uint i = 0; i < warmup_ids.length(); ++i) {
        if(ObjectExists(warmup_ids[i])) {
            QueueDeleteObjectID(warmup_ids[i]);
        }
    }

    warmup_ids.resize(0);
}

void Update(int is_paused) {
    Diagnostics();

    if(state == 1 || state == 2) {
        NanGuard();
    }

    if(state == 0) {
        if(the_time > kSpawnDelay) {
            string plan = ConfigHasKey("aio_test_plan") ? GetConfigValueString("aio_test_plan") : "mixed";
            BuildPlan(plan);

            if(ConfigHasKey("aio_test_repeats")) {
                repeats = max(1, GetConfigValueInt("aio_test_repeats"));
            }

            if(ConfigHasKey("aio_test_round_s")) {
                round_limit = max(10.0f, GetConfigValueFloat("aio_test_round_s"));
            }

            if(ConfigHasKey("aio_test_gap")) {  // how far apart the teams start
                float gap = max(1.5f, GetConfigValueFloat("aio_test_gap"));
                red_offset.x = -gap * 0.5f;
                blue_offset.x = gap * 0.5f;
            }

            Log(warning, "[AIO-TEST] plan=" + plan + " matchups=" + matchups.length() + " repeats=" + repeats + " difficulty=" + GetConfigValueFloat("game_difficulty"));

            if(!ConfigHasKey("aio_test_warmup") || GetConfigValueInt("aio_test_warmup") != 0) {
                StartWarmup();
                state = 5;
            } else {
                StartRound();
                state = 1;
            }

            state_time = the_time;
        }
    } else if(state == 5) {
        if(the_time - state_time > 3.0f) {
            EndWarmup();
            state = 3;  // next round after the usual pause
            state_time = the_time;
            --repeat_index;  // NextMatchup() will step back onto the first matchup
        }
    } else if(state == 1) {
        if(the_time - state_time > kNoticeDelay) {
            PaintTeams();
            NoticeEachOther();
            state = 2;
            state_time = the_time;
        }
    } else if(state == 2) {
        WatchKnockouts();
        WatchLoose();
        Watch();
        UpdateJumpers();
        int red = CountAwake(red_ids);
        int blue = CountAwake(blue_ids);

        if(red == 0 || blue == 0) {
            EndRound("knockout");
            state = 3;
            state_time = the_time;
        } else if(the_time - state_time > round_limit) {
            EndRound("timeout");
            state = 3;
            state_time = the_time;
        }
    } else if(state == 3) {
        if(the_time - state_time > kBetweenRounds) {
            if(NextMatchup()) {
                StartRound();
                state = 1;
                state_time = the_time;
            } else {
                Log(warning, "[AIO-TEST] done rounds=" + round_number + " red_wins=" + red_wins + " blue_wins=" + blue_wins + " draws=" + draws + " nan=" + nan_total);
                state = 4;
            }
        }
    }
}

bool HasFocus() {
    return false;
}

void ReceiveMessage(string message) {
}

void DrawGUI() {
}
