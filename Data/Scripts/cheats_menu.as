// Overgrowth Online: the Cheats and the Weather screens, opened from the pause menu or with their
// key (F9), included by level.as. In the settings' look (settings.as: other_title...), at the left,
// so the game is seen beside them. Options are config keys the gameplay layer reads live
// (gameplay/cheats.as, weather.as, aschar.as); buttons tell it what to do ("cheat_do ..."), and it
// tells what the screens show through the shared storage (CheatPublish).

#include "gameplay/cheat_lists.as"

string cheat_menu = "";        // "" closed, "Cheats", "Weather"
string cheat_menu_last = "Cheats";
string cheat_page_cheats, cheat_page_weather;  // the pages they were left at
bool cheat_menu_direct = false;  // opened with its key: closing goes back to the game
string cheat_signature = "";     // what the page was built from
float cheat_next_check = 0.0f;
IMText@ cheat_status_text;
string cheat_status_shown = "";

// Sliders with a normal value: let go close to it, they take it
array<string> cheat_snap_keys;
array<float> cheat_snap_ranges;

int cheat_colour_slot = -1;      // the colour the sliders edit (-1: none)
vec3 cheat_colour_last;
bool cheat_colour_unsaved = false;
IMImage@ cheat_colour_swatch;

// What changes shows only as the game runs (a new body, the sky): paused, it runs on for a moment
float cheat_run_for = 0.0f;
bool cheat_running = false;
float cheat_run_until = 0.0f;       // game time
float cheat_run_until_real = 0.0f;  // (at a quarter of the speed it isn't four times as long)
string cheat_weather_shown = "";

const array<string> kCheatSpeeds = {"25%", "50%", "Normal"};
const array<float> kCheatSpeedValues = {0.25f, 0.5f, 1.0f};
const array<string> kCheatCounts = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "10"};
const array<string> kWeatherTimes = {"Dawn", "Morning", "Noon", "Afternoon", "Dusk", "Night"};
const array<float> kWeatherTimeHours = {6.4f, 9.0f, 12.0f, 15.0f, 17.6f, 23.0f};
const array<string> kCheatKeyNames = {"F9", "F8", "F10", "F11", "F12"};
const array<string> kCheatKeys = {"f9", "f8", "f10", "f11", "f12"};

void CheatTell(const string &in what) {
    level.SendMessage("cheat_do " + what);
}

string CheatMenuKey() {
    return ConfigHasKey("aio_menu_key") ? GetConfigValueString("aio_menu_key") : "f9";
}

void CheatRun(float seconds) {
    if(!Online_IsActive() && CfgBool("aio_menu_pause", true)) cheat_run_for = max(cheat_run_for, seconds);
}

void CheatRunUpdate() {
    if(cheat_menu == "Weather") {
        string now = CfgInt("ow_kind", 0) + " " + CfgBool("ow_time_on", false) + " " + int(CfgFloat("ow_hour", 12.0f) * 20.0f) + " " + CfgFloat("ow_amount", 1.0f);
        if(now != cheat_weather_shown) CheatRun(0.15f);
        cheat_weather_shown = now;
    }
    if(cheat_run_for > 0.0f) {
        cheat_run_until = the_time + cheat_run_for;
        cheat_run_until_real = ui_time + cheat_run_for * 2.0f;
        cheat_run_for = 0.0f;
        if(!cheat_running) SetPaused(false);
        cheat_running = true;
    } else if(cheat_running && (the_time >= cheat_run_until || ui_time >= cheat_run_until_real)) {
        cheat_running = false;
        if(CfgBool("aio_menu_pause", true)) SetPaused(true);
    }
}

// What we may use: offline and on the host everything, a guest what the host allows
int CheatGroups() {
    if(!Online_IsActive() || !Online_IsClient()) return kCheatAll;
    return StorageHasInt32("cheat_groups") ? StorageGetInt32("cheat_groups") : 0;
}

array<string> CheatMenuPages() {
    if(cheat_menu == "Weather") {
        array<string> weather_pages = {"Weather", "Time of day"};
        return weather_pages;
    }
    array<string> pages;
    int groups = CheatGroups();
    bool guest = Online_IsActive() && Online_IsClient();
    if((groups & kCheatProtection) != 0) pages.insertLast("Protection");
    if((groups & kCheatStrength) != 0) pages.insertLast("Strength");
    if((groups & kCheatMovement) != 0) pages.insertLast("Movement");
    if((groups & kCheatLooks) != 0) {
        pages.insertLast("Character");
        pages.insertLast("Colours");
    }
    if(!guest) {
        pages.insertLast("Weapons");
        pages.insertLast("Enemies");
        pages.insertLast("World");
    }
    if(Online_IsActive()) pages.insertLast("Online");
    pages.insertLast("Options");
    return pages;
}

// Our character, or null
MovementObject@ CheatMe() {
    int id = StorageHasInt32("cheat_player") ? StorageGetInt32("cheat_player") : -1;
    if(id == -1 || !MovementObjectExists(id)) return null;
    return ReadCharacterID(id);
}

// ---- open and close ----------------------------------------------------------------

void CheatMenuBuild(const string &in page) {
    other_title = cheat_menu;
    other_pages = CheatMenuPages();
    @other_page = @CheatMenuPage;
    @other_message = @CheatMenuMessage;
    draw_settings = true;
    imGUI.clear();
    imGUI.setup();
    ResetController();
    BuildUI(other_pages.find(page) >= 0 ? page : other_pages[0]);
    cheat_signature = CheatSignature();
}

void OpenCheatMenu(const string &in which, bool direct) {
    cheat_menu = which;
    cheat_menu_last = which;
    cheat_menu_direct = direct;
    StorageSetInt32("cheat_menu", 1);
    CheatTell("opened");
    if(direct) {
        has_gui = true;
        menu_paused = true;
    }
    SetPaused(CfgBool("aio_menu_pause", true));
    CheatMenuBuild(which == "Weather" ? cheat_page_weather : cheat_page_cheats);
}

void CloseCheatMenu() {
    if(cheat_colour_unsaved) CheatTell("save_colours");
    cheat_colour_unsaved = false;
    cheat_menu = "";
    cheat_running = false;
    cheat_run_for = 0.0f;
    cheat_weather_shown = "";
    other_title = "";
    other_pages.resize(0);
    @other_page = null;
    @other_message = null;
    @cheat_status_text = null;
    @cheat_colour_swatch = null;
    draw_settings = false;
    category_elements.resize(0);
    gui_elements.resize(0);
    StorageSetInt32("cheat_menu", 0);
    CheatTell("closed");
}

// Its Back button, and Esc: where it was opened from
void CheatMenuBack() {
    CloseCheatMenu();
    if(cheat_menu_direct) {
        toggle_gui = true;
    } else {
        SetPaused(true);
        AddPauseMenu();
    }
}

void CheatMenuKeyPressed() {
    string kind = PauseKind();
    if(cheat_menu != "") {
        CloseCheatMenu();
        toggle_gui = true;  // (back in the game)
    } else if(!draw_settings && !toggle_gui && kind != "dressing" && kind.findFirst("camp_") != 0) {
        OpenCheatMenu(kind == "game_guest" ? "Cheats" : cheat_menu_last, !has_gui);
    }
}

// What decides what a page shows, beyond its own options
string CheatSignature() {
    string s = join(CheatMenuPages(), ",");
    if(current_screen == "Online") s += "|" + StorageGetString("cheat_players");
    if(current_screen == "Character" || current_screen == "Colours") {
        MovementObject@ me = CheatMe();
        s += "|" + (me is null ? "" : me.GetID() + me.char_path);
    }
    return s;
}

// Every update (level.as)
void UpdateCheatMenu() {
    if(GetInputPressed(0, CheatMenuKey())) CheatMenuKeyPressed();
    if(cheat_menu == "") return;

    string status = StorageGetString("cheat_status");
    if(status != cheat_status_shown && cheat_status_text !is null) {
        cheat_status_shown = status;
        cheat_status_text.setText(status == "" ? " " : status);
    }
    CheatColourUpdate();
    CheatRunUpdate();
    if(active_slider != -1 || OptionMenuOpen()) return;

    bool snapped = false;
    for(uint i = 0; i < cheat_snap_keys.length(); ++i) {
        float off = abs(GetConfigValueFloat(cheat_snap_keys[i]) - 1.0f);
        if(off > 0.0f && off < cheat_snap_ranges[i] * 0.015f) {
            SetConfigValueFloat(cheat_snap_keys[i], 1.0f);
            snapped = true;
        }
    }
    if(snapped) RefreshAllOptions();

    if(ui_time < cheat_next_check) return;
    cheat_next_check = ui_time + 0.25f;
    string signature = CheatSignature();
    if(signature != cheat_signature) {
        bool same_pages = join(CheatMenuPages(), ",") == join(other_pages, ",");
        cheat_signature = signature;
        if(same_pages) SwitchSettingsScreen(current_screen);
        else CheatMenuBuild(current_screen);
    }
}

// ---- widgets -----------------------------------------------------------------------

void CheatSlider(const string &in text, const string &in key, float low, float high) {
    AddUnitSlider(text, settings_content, Option(key, 1.0f), low, high, low * 100.0f, high * 100.0f, "%");
    cheat_snap_keys.insertLast(key);
    cheat_snap_ranges.insertLast(high - low);
}

// Choices in rows, the one in use gold; a click sends the message with its number
void AddChoices(const array<string> &in names, const string &in message, int columns, int selected) {
    float width = 800.0f / float(columns);
    IMDivider@ row;
    for(uint i = 0; i < names.length(); ++i) {
        if(int(i) % columns == 0) {
            IMDivider new_row("choices" + message + i, DOHorizontal);
            new_row.setSizeX(800.0f);
            new_row.setAlignment(CALeft, CACenter);
            @row = @new_row;
            settings_content.append(row);
        }
        IMContainer box(width, 64.0f);
        box.setAlignment(CACenter, CACenter);
        IMImage back(button_background_diamond_thin);
        back.setSize(vec2(width - 12.0f, 54.0f));
        back.setClip(false);
        box.addFloatingElement(back, "back", vec2(6.0f, 5.0f), 1);
        IMText label(names[i], button_font_extra_small);
        label.setZOrdering(3);  // (under an open list's 4)
        if(int(i) == selected) label.setColor(HexColor("#F2C759"));
        label.addMouseOverBehavior(text_color_mouse_over, "");
        box.setElement(label);
        IMMessage on_click(message, int(i));
        box.addLeftMouseClickBehavior(IMFixedMessageOnClick(on_click), "");
        box.addLeftMouseClickBehavior(button_press_sound, "");
        AddControllerItem(box, on_click);
        row.append(box);
    }
}

// A checkbox that isn't a config key: a click sends the message with its number
void AddTick(const string &in text, bool on, const string &in message, int number) {
    IMContainer row(800.0f, 65.0f);
    row.setAlignment(CALeft, CACenter);
    IMImage box(checkbox);
    box.scaleToSizeX(checkbox_size);
    box.setClip(false);
    float top = (65.0f - checkbox_size) * 0.5f;
    row.addFloatingElement(box, "box", vec2(210.0f, top), 1);
    if(on) {
        IMImage tick(checkmark);
        tick.scaleToSizeX(checkmark_size);
        tick.setClip(false);
        row.addFloatingElement(tick, "tick", vec2(210.0f, top), 2);
    }
    IMText label(text, PauseFont(text, button_font_small));
    label.addMouseOverBehavior(text_color_mouse_over, "");
    row.addFloatingElement(label, "label", vec2(290.0f, 4.0f), 3);
    IMMessage on_click(message, number);
    row.addLeftMouseClickBehavior(IMFixedMessageOnClick(on_click), "");
    row.addLeftMouseClickBehavior(button_press_sound, "");
    AddControllerItem(row, on_click);
    settings_content.append(row);
}

void AddCheatDropDown(const string &in text, const string &in key, const array<string> &in names) {
    array<int> values;
    for(uint i = 0; i < names.length(); ++i) values.insertLast(i);
    AddDropDown(text, settings_content, DropdownConfiguration(values, names, Option(key, 0)));
}

// Under every page: what the last button did
void AddStatus() {
    IMContainer row(800.0f, 50.0f);
    row.setAlignment(CACenter, CACenter);
    cheat_status_shown = StorageGetString("cheat_status");
    IMText text(cheat_status_shown == "" ? " " : cheat_status_shown, button_font_extra_small);
    text.setColor(HexColor("#F2C759"));
    text.setZOrdering(3);
    row.setElement(text);
    @cheat_status_text = @text;
    settings_content.append(row);
}

void AddCheatsOff() {
    AddBasicButton("All cheats off", "cheat_reset", 400, settings_content);
    AddStatus();
}

// ---- pages -------------------------------------------------------------------------

bool CheatMenuPage(const string &in page) {
    current_screen = page;
    if(page != (cheat_menu == "Weather" ? cheat_page_weather : cheat_page_cheats)) CheatTell("opened");  // (the last page's answer goes)
    if(cheat_menu == "Weather") cheat_page_weather = page;
    else cheat_page_cheats = page;
    cheat_snap_keys.resize(0);
    cheat_snap_ranges.resize(0);
    cheat_colour_slot = -1;
    @cheat_status_text = null;
    @cheat_colour_swatch = null;

    if(page == "Protection") {
        AddCheckBox("God mode", settings_content, Option("otr_god", false));
        AddCheckBox("No bleeding", settings_content, Option("otr_no_bleed", false));
        AddCheckBox("Unbreakable block", settings_content, Option("otr_block", false));
        AddCheckBox("No fall damage", settings_content, Option("otr_no_fall", false));
        AddCheckBox("Can't be disarmed", settings_content, Option("otr_no_disarm", false));
        CheatSlider("Damage taken", "otr_damage_taken", 0.0f, 3.0f);
        AddUnitSlider("Healing a second", settings_content, Option("otr_regen", 0.0f), 0.0f, 0.5f, 0.0f, 50.0f, "%");
        AddBasicButton("Heal me", "cheat_heal", 400, settings_content);
        AddCheatsOff();
    } else if(page == "Strength") {
        CheatSlider("Attack damage", "otr_attack_damage", 0.5f, 10.0f);
        CheatSlider("Attack speed", "otr_attack_speed", 0.5f, 2.0f);
        CheatSlider("Knockback", "otr_knockback", 0.0f, 5.0f);
        AddCheatsOff();
    } else if(page == "Movement") {
        CheatSlider("Movement speed", "otr_speed", 0.5f, 3.0f);
        CheatSlider("Jump power", "otr_jump", 0.5f, 3.0f);
        AddSection("Teleport", settings_content);
        AddBasicButton("Go where you look", "cheat_teleport", 400, settings_content);
        array<string> saves = {"Save place 1", "Save place 2", "Save place 3"};
        array<string> loads = {"Go to place 1", "Go to place 2", "Go to place 3"};
        AddChoices(saves, "cheat_save", 3, -1);
        AddChoices(loads, "cheat_load", 3, -1);
        AddCheatsOff();
    } else if(page == "Character") {
        CheatCharacterPage();
    } else if(page == "Colours") {
        CheatColoursPage();
    } else if(page == "Weapons") {
        AddNote("Into your hand when it's empty, else at your feet", settings_content);
        AddChoices(kCheatWeaponNames, "cheat_weapon", 3, -1);
        AddStatus();
    } else if(page == "Enemies") {
        AddCheckBox("Peaceful enemies", settings_content, Option("otr_peaceful", false));
        array<string> all = {"Knock out all", "Kill all", "Revive everyone"};
        AddChoices(all, "cheat_everyone", 3, -1);
        AddSection("Spawn", settings_content);
        AddCheatDropDown("Species", "otr_sp_species", kCheatSpecies);
        AddCheatDropDown("Side", "otr_sp_side", kCheatSides);
        AddCheatDropDown("AI", "otr_sp_ai", kCheatAIs);
        AddCheatDropDown("Weapon", "otr_sp_weapon", kCheatSpawnWeapons);
        array<int> counts;
        for(uint i = 0; i < kCheatCounts.length(); ++i) counts.insertLast(i + 1);
        AddDropDown("How many", settings_content, DropdownConfiguration(counts, kCheatCounts, Option("otr_sp_count", 1)));
        array<string> spawning = {"Spawn", "Remove spawned"};
        AddChoices(spawning, "cheat_spawn", 2, -1);
        AddCheatsOff();
    } else if(page == "World") {
        CheatSlider("Game speed", "global_time_scale_mult", 0.1f, 2.0f);
        int speed = -1;
        for(uint i = 0; i < kCheatSpeedValues.length(); ++i) {
            if(abs(CfgFloat("global_time_scale_mult", 1.0f) - kCheatSpeedValues[i]) < 0.001f) speed = i;
        }
        AddChoices(kCheatSpeeds, "cheat_speed", 3, speed);
        CheatSlider("Gravity", "otr_gravity", 0.1f, 2.0f);
        AddNote("Bodies and dropped items: from the next level on", settings_content);
        AddCheatsOff();
    } else if(page == "Online") {
        CheatOnlinePage();
    } else if(page == "Options") {
        AddCheckBox("Show what's on in the HUD", settings_content, Option("otr_hud_line", true));
        if(!Online_IsActive()) AddCheckBox("Pause the game behind this", settings_content, Option("aio_menu_pause", true));
        if(!ConfigHasKey("aio_menu_key")) SetConfigValueString("aio_menu_key", "f9");
        AddDropDown("Key that opens this", settings_content, DropdownConfiguration(kCheatKeys, kCheatKeyNames, "aio_menu_key"));
        AddSection("For the curious", settings_content);
        AddCheckBox("AI state above enemies", settings_content, Option("debug_show_ai_state", false));
        AddCheckBox("Stealth icons", settings_content, Option("debug_draw_stealth_debug", false));
        AddCheckBox("Log the Insane AI's moves", settings_content, Option("aio_debug_log", false));
    } else if(page == "Weather") {
        if(Online_IsActive()) AddNote("Everyone in your game gets it", settings_content);
        int kind = max(0, min(int(kWeatherNames.length()) - 1, CfgInt("ow_kind", kWeatherOwn)));
        AddChoices(kWeatherNames, "weather_kind", 3, kind);
        if(kind >= kWeatherRain && kind <= kWeatherBlizzard) {
            AddUnitSlider("How much falls", settings_content, Option("ow_amount", 1.0f), 0.2f, 2.0f, 20.0f, 200.0f, "%");
            cheat_snap_keys.insertLast("ow_amount");
            cheat_snap_ranges.insertLast(1.8f);
        }
    } else if(page == "Time of day") {
        if(Online_IsActive()) AddNote("Everyone in your game gets it", settings_content);
        AddCheckBox("Set the time of day", settings_content, Option("ow_time_on", false));
        if(CfgBool("ow_time_on", false)) {
            AddUnitSlider("Time", settings_content, Option("ow_hour", 12.0f), 0.0f, 24.0f, 0.0f, 24.0f, "clock");
            AddChoices(kWeatherTimes, "weather_time", 3, -1);
            AddCheckBox("Time passes", settings_content, Option("ow_time_runs", false));
            if(CfgBool("ow_time_runs", false)) {
                AddUnitSlider("A day lasts", settings_content, Option("ow_day_minutes", 24.0f), 2.0f, 120.0f, 2.0f, 120.0f, " min");
            }
        } else {
            AddNote("Off: the level's own light", settings_content);
        }
    } else {
        return false;
    }
    cheat_signature = CheatSignature();
    return true;
}

void CheatCharacterPage() {
    int species = max(0, min(int(kSkinSpecies.length()) - 1, CfgInt("otr_skin_species", 0)));
    AddButtonRow(kSkinSpecies, "cheat_species", kSkinSpecies[species]);
    MovementObject@ me = CheatMe();
    array<string> names;
    int selected = -1;
    for(uint i = 0; i < kSkins[species].length(); ++i) {
        names.insertLast(SkinName(species, i));
        if(me !is null && me.char_path == SkinPath(species, i)) selected = i;
    }
    AddChoices(names, "cheat_skin", 3, selected);
    AddCheckBox("Keep in every level", settings_content, Option("otr_skin_keep", false));
    AddStatus();
}

const array<string> kColourKinds = {"", "Fur", "Cloth", "Detail"};
int cheat_colour_pick = -1;  // the slot picked last

void CheatColoursPage() {
    MovementObject@ me = CheatMe();
    array<string> names;
    array<int> slots;
    if(me !is null) {
        me.Execute("OtrQueryChannels();");
        int len = min(4, ReadObjectFromID(me.GetID()).GetNumPaletteColors());
        for(int i = 0; i < len; ++i) {
            int kind = me.GetArrayIntVar("otr_channel_kinds", i);
            if(kind <= 0) continue;
            slots.insertLast(i);
            names.insertLast(kColourKinds[kind] + " " + (i + 1));
        }
    }
    if(slots.length() == 0) {
        AddNote(me is null ? "No character of yours here" : "This character's colours can't be changed", settings_content);
        return;
    }
    if(slots.find(cheat_colour_pick) < 0) cheat_colour_pick = slots[0];
    AddButtonRow(names, "cheat_colour", names[slots.find(cheat_colour_pick)]);

    cheat_colour_last = ReadObjectFromID(me.GetID()).GetPaletteColor(cheat_colour_pick);
    SetConfigValueFloat("otr_edit_red", cheat_colour_last.x);
    SetConfigValueFloat("otr_edit_green", cheat_colour_last.y);
    SetConfigValueFloat("otr_edit_blue", cheat_colour_last.z);
    cheat_colour_last = CheatColourSliders();
    cheat_colour_slot = cheat_colour_pick;

    IMContainer swatch_row(800.0f, 90.0f);
    IMImage swatch(white_background);
    swatch.setSize(vec2(740.0f, 60.0f));
    swatch.setColor(vec4(cheat_colour_last, 1.0f));
    swatch_row.addFloatingElement(swatch, "swatch", vec2(6.0f, 15.0f), 2);
    @cheat_colour_swatch = @swatch;
    settings_content.append(swatch_row);

    AddUnitSlider("Red", settings_content, "otr_edit_red", 0.0f, 1.0f, 0.0f, 255.0f, "");
    AddUnitSlider("Green", settings_content, "otr_edit_green", 0.0f, 1.0f, 0.0f, 255.0f, "");
    AddUnitSlider("Blue", settings_content, "otr_edit_blue", 0.0f, 1.0f, 0.0f, 255.0f, "");
    AddBasicButton("Random colours", "cheat_random", 400, settings_content);
    AddCheckBox("Keep in every level", settings_content, Option("otr_skin_keep", false));
}

vec3 CheatColourSliders() {
    return vec3(GetConfigValueFloat("otr_edit_red"), GetConfigValueFloat("otr_edit_green"), GetConfigValueFloat("otr_edit_blue"));
}

// The colour follows its sliders; kept once they are let go
void CheatColourUpdate() {
    if(cheat_colour_slot >= 0) {
        vec3 colour = CheatColourSliders();
        MovementObject@ me = CheatMe();
        if(distance(colour, cheat_colour_last) > 0.001f && me !is null) {
            cheat_colour_last = colour;
            ReadObjectFromID(me.GetID()).SetPaletteColor(cheat_colour_slot, colour);
            if(cheat_colour_swatch !is null) cheat_colour_swatch.setColor(vec4(colour, 1.0f));
            cheat_colour_unsaved = true;
        }
    }
    if(cheat_colour_unsaved && active_slider == -1) {
        cheat_colour_unsaved = false;
        CheatTell("save_colours");
    }
}

void CheatOnlinePage() {
    if(Online_IsClient()) {
        AddNote(CheatGroups() == 0 ? "The host hasn't allowed you any cheats" : "The host lets you use these cheats", settings_content);
        AddNote("The world is always the host's", settings_content);
        return;
    }
    AddCheatDropDown("Who may cheat", "otr_mp_who", kCheatWho);
    int who = CfgInt("otr_mp_who", 0);
    if(who != 0) {
        AddSection("With what", settings_content);
        int groups = CfgInt("otr_mp_groups", kCheatAll);
        AddTick("Protection", (groups & kCheatProtection) != 0, "cheat_group", kCheatProtection);
        AddTick("Strength", (groups & kCheatStrength) != 0, "cheat_group", kCheatStrength);
        AddTick("Movement", (groups & kCheatMovement) != 0, "cheat_group", kCheatMovement);
        AddTick("Looks", (groups & kCheatLooks) != 0, "cheat_group", kCheatLooks);
    }
    if(who == 2) {
        AddSection("Who", settings_content);
        string all = StorageGetString("cheat_players");
        array<string>@ lines = all.split("\n");
        int shown = 0;
        for(uint i = 0; i < lines.length() && shown < 8; ++i) {  // "<character> <1: chosen> <name>"
            int first = lines[i].findFirst(" ");
            if(first < 0) continue;
            bool chosen = lines[i].substr(first + 1, 1) == "1";
            AddTick(PauseCut(lines[i].substr(first + 3), 20), chosen, "cheat_player", atoi(lines[i].substr(0, first)));
            ++shown;
        }
        if(shown == 0) AddNote("Nobody else is here yet", settings_content);
    }
    AddNote("Enemies, weapons and the world are always yours alone", settings_content);
}

// ---- buttons -----------------------------------------------------------------------

// A message of these pages; false: the settings' own
bool CheatMenuMessage(IMMessage@ message) {
    string name = message.name;
    if(name.findFirst("cheat_") != 0 && name.findFirst("weather_") != 0) return false;
    int n = message.numInts() > 0 ? message.getInt(0) : 0;
    bool again = true;  // build the page again: it shows the change

    if(name == "cheat_reset") {
        CheatTell("reset");
        CheatRun(0.1f);
    } else if(name == "cheat_species") {
        SetConfigValueInt("otr_skin_species", max(0, kSkinSpecies.find(message.getString(0))));
    } else if(name == "cheat_skin") {
        CheatTell("skin " + n);
        CheatRun(0.3f);
    } else if(name == "cheat_random") {
        CheatTell("random_colours");
    } else if(name == "cheat_colour") {
        string text = message.getString(0);  // ("Fur 1": its slot at the end)
        cheat_colour_pick = atoi(text.substr(text.length() - 1)) - 1;
    } else if(name == "cheat_speed") {
        SetConfigValueFloat("global_time_scale_mult", kCheatSpeedValues[n]);
    } else if(name == "cheat_group") {
        SetConfigValueInt("otr_mp_groups", CfgInt("otr_mp_groups", kCheatAll) ^ n);
    } else if(name == "cheat_player") {
        CheatTell("choose " + n);
    } else if(name == "weather_kind") {
        SetConfigValueInt("ow_kind", n);
    } else if(name == "weather_time") {
        SetConfigValueFloat("ow_hour", kWeatherTimeHours[n]);
    } else {
        again = false;  // (only the line at the bottom changes)
        CheatRun(name == "cheat_spawn" ? 0.6f + 0.05f * CfgInt("otr_sp_count", 1) : name == "cheat_everyone" ? 0.6f : 0.3f);
        if(name == "cheat_heal") CheatTell("heal");
        else if(name == "cheat_teleport") CheatTell("teleport");
        else if(name == "cheat_save") CheatTell("save " + n);
        else if(name == "cheat_load") CheatTell("load " + n);
        else if(name == "cheat_weapon") CheatTell("weapon " + n);
        else if(name == "cheat_everyone") CheatTell(n == 0 ? "knock_out" : n == 1 ? "kill" : "revive");
        else if(name == "cheat_spawn") CheatTell(n == 0 ? "spawn" : "remove");
    }
    if(again) SwitchSettingsScreen(current_screen);
    return true;
}
