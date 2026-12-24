// Overgrowth Online: the Cheats and the Weather screens, opened from the pause menu or with their
// key (F9), included by level.as. In the settings' look (settings.as: other_title...), the Weather a
// page alone, with the sky going on behind it. Options are config keys the gameplay layer reads live
// (gameplay/cheats.as, weather.as, aschar.as); buttons tell it what to do ("cheat_do ..."), and it
// tells what the screens show through the shared storage (CheatPublish).

#include "gameplay/cheat_lists.as"
#include "gameplay/season_names.as"

string cheat_menu = "";        // "" closed, "Cheats", "Weather"
string cheat_menu_last = "Cheats";
string cheat_page_cheats;        // the page they were left at
bool cheat_menu_hidden = false;  // (Tab: the game alone is seen)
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
        array<string> weather_pages = {"Weather"};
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
    other_keys.resize(0);
    other_under = "";
    if(cheat_menu == "Weather") {
        other_keys = {"Tab", "Hide the menu"};
        other_under = Online_IsActive() ? "Everyone in your game gets it" : "The sky behind changes while you choose";
    }
    draw_settings = true;
    cheat_menu_hidden = false;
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
    // (paused, the sky, the rain and the wind go on behind the weather)
    SetSkyRunsPaused(which == "Weather");
    StorageSetInt32("weather_menu", which == "Weather" ? 1 : 0);
    MenuFits(which == "Weather" ? 1.0f : 2.0f);  // (the longest of all pages)
    MenuSpace(true);
    CheatMenuBuild(which == "Weather" ? "Weather" : cheat_page_cheats);
}

void CloseCheatMenu() {
    if(cheat_colour_unsaved) CheatTell("save_colours");
    cheat_colour_unsaved = false;
    cheat_menu = "";
    cheat_menu_hidden = false;
    SetSkyRunsPaused(false);
    StorageSetInt32("weather_menu", 0);
    MenuFits(2.0f);
    MenuSpace(true);
    cheat_running = false;
    cheat_run_for = 0.0f;
    other_title = "";
    other_under = "";
    other_keys.resize(0);
    other_pages.resize(0);
    @other_page = null;
    @other_message = null;
    @cheat_status_text = null;
    @cheat_colour_swatch = null;
    draw_settings = false;
    category_elements.resize(0);
    gui_elements.resize(0);
    ink_row_lights.resize(0);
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
    if(current_screen == "Weather") s += (CfgBool("ow_time_on", false) ? "|time|" : "|") + StorageGetInt32("weather_live") + (WeatherByItself() ? "|" + StorageGetInt32("weather_now") : "") +
        (CfgBool("ow_year_on", false) ? "|year" : "|") + StorageGetInt32("weather_year") / 100;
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
    if(cheat_menu == "Weather" && (GetInputPressed(0, "tab") || GetInputPressed(controller_player, "menu_extra"))) cheat_menu_hidden = !cheat_menu_hidden;
    if(cheat_menu == "Weather") WeatherSliderTouched();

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

// Choices in rows, the one in use red; a click sends the message with its number
void AddChoices(const array<string> &in names, const string &in message, int columns, int selected) {
    array<IMMessage@> messages;
    for(uint i = 0; i < names.length(); ++i) messages.insertLast(IMMessage(message, int(i)));
    InkTiles(settings_content, names, messages, columns, selected, kInkRow, 54.0f);
}

// A checkbox that isn't a config key: a click sends the message with its number
void AddTick(const string &in text, bool on, const string &in message, int number) {
    IMContainer@ row = InkRow("");
    IMImage@ tick = InkTick(row, text, kInkRowHeight);
    if(on) tick.setColor(kInkValue);
    IMMessage on_click(message, number);
    row.addLeftMouseClickBehavior(IMFixedMessageOnClick(on_click), "");
    InkChoice(row, on_click);
    settings_content.append(row);
}

void AddCheatDropDown(const string &in text, const string &in key, const array<string> &in names) {
    array<int> values;
    for(uint i = 0; i < names.length(); ++i) values.insertLast(i);
    AddDropDown(text, settings_content, DropdownConfiguration(values, names, Option(key, 0)));
}

// Under every page: what the last button did
void AddStatus() {
    IMContainer row(kInkRow, 50.0f);
    row.setAlignment(CALeft, CACenter);
    cheat_status_shown = StorageGetString("cheat_status");
    IMText text(cheat_status_shown == "" ? " " : cheat_status_shown, button_font_extra_small);
    text.setColor(kInkValue);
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
    if(cheat_menu != "Weather" && page != cheat_page_cheats) CheatTell("opened");  // (the last page's answer goes)
    if(cheat_menu != "Weather") cheat_page_cheats = page;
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
        WeatherPage();
    } else {
        return false;
    }
    cheat_signature = CheatSignature();
    return true;
}

// The season, the weather and the time of day, on one page
const float kWeatherWidth = 900.0f;
// (generated maps, whose sky is a live one: rain and storm are snow and blizzard in winter, WeatherInSeason)
const array<int> kWeatherLive = {-1, kWeatherClear, kWeatherHeaps, kWeatherCloudy, kWeatherTowers, kWeatherOvercast, kWeatherMist, kWeatherRain, kWeatherStorm, kWeatherOwn};
// (levels with a picture for a sky: what it can show)
const array<int> kWeatherPicture = {kWeatherOwn, kWeatherCloudy, kWeatherRain, kWeatherStorm, kWeatherSnow, kWeatherBlizzard};
const array<string> kWeatherIcons = {"itself", "own", "cloudy", "rain", "storm", "snow", "blizzard", "clear", "fair", "towers", "overcast", "mist"};  // by itself, then by kind
const array<string> kWeatherTiles = {"By itself", "", "Cloudy", "Rain", "Storm", "Snow", "Blizzard", "Clear", "Fair", "Towering", "Overcast", "Mist"};
const array<string> kSeasonIcons = {"spring", "summer", "autumn", "winter"};
float weather_hour_shown = -1.0f;

string FrontName(int front, bool winter) {
    string name = kFrontNames[front % 8];
    return !winter ? name : name == "rain" ? "snow" : name == "a storm" ? "a blizzard" : name;
}

// It changes as it likes: generated maps, whose sky can (gameplay/fronts.as)
bool WeatherByItself() {
    return StorageGetInt32("weather_live") != 0 && CfgInt("ow_kind", kWeatherOwn) == kWeatherOwn && CfgBool("ow_changes", true);
}

// The season, and with it what can fall: chosen first
void SeasonTiles() {
    int season = max(0, min(3, StorageGetInt32("weather_year") / 100));
    if(CfgBool("ow_year_runs", false) && !CfgBool("ow_year_on", false)) {  // (ticked on the map's own season: it goes on from there)
        SetConfigValueFloat("ow_year", StorageGetInt32("weather_year") / 100.0f);
        SetConfigValueBool("ow_year_on", true);
    }
    bool year_on = CfgBool("ow_year_on", false);
    array<string> names = {"Map's own"}, icons = {kInkPath + "weather_own.png"};
    array<IMMessage@> messages = {IMMessage("weather_season", -1)};
    for(uint i = 0; i < kSeasonNames.length(); ++i) {
        names.insertLast(kSeasonNames[i]);
        icons.insertLast(kInkPath + "weather_" + kSeasonIcons[i] + ".png");
        messages.insertLast(IMMessage("weather_season", int(i)));
    }
    InkTiles(settings_content, names, messages, 5, year_on ? 1 + season : 0, kWeatherWidth, 108.0f, icons);
    AddCheckBox(year_on ? "The year goes on" : "The year goes on (now: " + kSeasonNames[season] + ")", settings_content, Option("ow_year_runs", false), 0.0f);
    if(CfgBool("ow_year_runs", false)) {
        AddUnitSlider("Days in a season", settings_content, Option("ow_season_days", 3.0f), 1.0f, 30.0f, 1.0f, 30.0f, " days", true, kWeatherWidth);
    }
    settings_content.appendSpacer(14.0f);
}

void WeatherPage() {
    bool live = StorageGetInt32("weather_live") != 0;
    bool winter = live && StorageGetInt32("weather_year") >= 300;
    Option("ow_changes", true);
    if(live) {
        AddCheckBox("A new day every time you play", settings_content, Option("ow_random", true), 0.0f);
        settings_content.appendSpacer(8.0f);
        SeasonTiles();
    }

    bool itself = WeatherByItself();
    int kind = CfgInt("ow_kind", kWeatherOwn);
    if(live) kind = WeatherInSeason(kind, winter);
    const string own = live ? "Map's own" : "Level's own";
    array<string> names, icons;
    array<IMMessage@> messages;
    int chosen = -1;
    for(uint i = 0; i < (live ? kWeatherLive.length() : kWeatherPicture.length()); ++i) {
        int that = live ? WeatherInSeason(kWeatherLive[i], winter) : kWeatherPicture[i];
        names.insertLast(that == kWeatherOwn ? own : kWeatherTiles[that + 1]);
        icons.insertLast(kInkPath + "weather_" + kWeatherIcons[that + 1] + ".png");
        messages.insertLast(IMMessage("weather_kind", that));
        if(that == (itself ? -1 : kind)) chosen = i;
    }
    InkTiles(settings_content, names, messages, live ? 5 : 3, chosen, kWeatherWidth, live ? 108.0f : 138.0f, icons);

    int now = StorageGetInt32("weather_now");
    if(itself && now > 0) {
        int minutes = now / 100;
        AddNote("Now: " + FrontName(now % 10 - 1, winter) + ". Next: " + FrontName(now / 10 % 10, winter) +
            (minutes < 1 ? ", any moment" : ", in about " + minutes + (minutes == 1 ? " minute" : " minutes")), settings_content);
    }
    if(kind >= kWeatherRain && kind <= kWeatherBlizzard) {
        AddUnitSlider("How much falls", settings_content, Option("ow_amount", 1.0f), 0.2f, 2.0f, 20.0f, 200.0f, "%", true, kWeatherWidth);
        cheat_snap_keys.insertLast("ow_amount");
        cheat_snap_ranges.insertLast(1.8f);
    }
    settings_content.appendSpacer(14.0f);

    Option("ow_time_on", false);
    AddUnitSlider("Time of day", settings_content, Option("ow_hour", 12.0f), 0.0f, 24.0f, 0.0f, 24.0f, "clock", true, kWeatherWidth, kInkPath + "day.png");
    weather_hour_shown = GetConfigValueFloat("ow_hour");
    names = {own};
    messages = {IMMessage("weather_time", -1)};
    for(uint i = 0; i < kWeatherTimes.length(); ++i) {
        names.insertLast(kWeatherTimes[i]);
        messages.insertLast(IMMessage("weather_time", int(i)));
    }
    bool time_on = CfgBool("ow_time_on", false);
    InkWords(settings_content, names, messages, time_on ? -1 : 0, kWeatherWidth);
    bool own_clock = live && !time_on;  // (the map's own day goes on by itself)
    Option("ow_time_runs", false);
    if(time_on || own_clock) {
        settings_content.appendSpacer(10.0f);
        if(time_on) AddCheckBox("Time passes", settings_content, "ow_time_runs", 0.0f);
        if(own_clock || CfgBool("ow_time_runs", false)) {
            AddUnitSlider("A day lasts", settings_content, Option("ow_day_minutes", 24.0f), 2.0f, 120.0f, 2.0f, 120.0f, " min", true, kWeatherWidth);
        }
    }
}

// The time's slider sets the time of day, also where the level's own light was; and it follows the
// time that passes
void WeatherSliderTouched() {
    float hour = GetConfigValueFloat("ow_hour");
    if(weather_hour_shown < 0.0f || abs(hour - weather_hour_shown) < 0.002f) return;
    weather_hour_shown = hour;
    if(!CfgBool("ow_time_on", false)) {
        SetConfigValueBool("ow_time_on", true);
        RefreshAllOptions();
    } else if(active_slider == -1 && !OptionMenuOpen()) {
        RefreshAllOptions();
    }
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

    IMContainer swatch_row(kInkRow, 90.0f);
    IMImage swatch(white_background);
    swatch.setSize(vec2(kInkRow, 60.0f));
    swatch.setColor(vec4(cheat_colour_last, 1.0f));
    swatch_row.addFloatingElement(swatch, "swatch", vec2(0.0f, 10.0f), 2);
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
        SetConfigValueInt("ow_kind", max(0, n));  // (below none: it changes by itself)
        if(n <= 0) SetConfigValueBool("ow_changes", n < 0);
    } else if(name == "weather_time") {
        SetConfigValueBool("ow_time_on", n >= 0);
        // (dawn and dusk are when the sun of that season rises and sets)
        float rises = StorageGetInt32("weather_live") != 0 ? SunriseAt(StorageGetInt32("weather_year") / 100.0f) : 6.0f;
        if(n >= 0) SetConfigValueFloat("ow_hour", n == 0 ? rises + 0.4f : n == 4 ? 23.6f - rises : kWeatherTimeHours[n]);
    } else if(name == "weather_season") {
        SetConfigValueBool("ow_year_on", n >= 0);
        if(n >= 0) SetConfigValueFloat("ow_year", kSeasonTimes[n]);
        else SetConfigValueBool("ow_year_runs", false);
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
