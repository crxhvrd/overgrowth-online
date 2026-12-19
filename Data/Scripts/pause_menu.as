// Overgrowth Online: the pause menu (Esc), included by level.as. One menu for each place it
// opens in, offering only what makes sense there:
//   single      a level alone            Resume, Restart level, Cheats, Weather, Settings, the menu before, Main menu
//   editor      the level editor alone   the same and Media mode
//   dressing    Your character           Resume, Settings, Multiplayer
//   camp_host   the camp, its host       Resume, Invite friends, Settings, Close camp
//   camp_guest  the camp, a guest        Resume, Invite friends, Settings, Leave camp
//   game_host   an online game, its host Resume, Restart, Back to camp, Cheats, Weather, Invite friends, Settings, End session
//   game_guest  an online game, a guest  Resume, (Cheats,) Invite friends, Settings, Leave game
// What changes the game for other players asks first (pause_page). Online the players are listed.

string pause_page = "";      // "" the buttons, else the question asked: "restart", "camp", "end"
string pause_shown = "";     // what the menu was built from: built again when it changes
string pause_offered = "";   // its buttons, in order (the tests read it)
float pause_next_check = 0.0f;

const float kPauseWidth = 820.0f;
const float kPausePlayersWidth = 800.0f;
const float kPauseButton = 640.0f;
const float kPauseTop = 165.0f;   // the panel's head, above what it holds
const int kPauseMaxPlayers = 12;
const vec4 kPauseInk = vec4(0.0f, 0.0f, 0.0f, 0.85f);

FontSetup pause_line_font("Cella", 40, HexColor("#D6D6D6"), true);
FontSetup pause_note_font("Cella", 32, HexColor("#9A9A9A"), true);
FontSetup pause_name_font("edosz", 46, HexColor("#E6E6E6"), true);
FontSetup pause_tag_font("edosz", 36, HexColor("#F2C759"), true);

// (the game's own fonts have no Cyrillic)
FontSetup PauseFont(const string &in text, FontSetup base) {
    for(uint i = 0; i < text.length(); ++i) {
        if(text[i] >= 128) return FontSetup("Lato-Regular", base.size, base.color, true);
    }
    return base;
}

string PauseCut(const string &in text, uint most) {
    if(text.length() <= most) return text;
    uint end = most - 2;
    while(end > 0 && (text[end] & 0xC0) == 0x80) --end;  // (not inside a UTF-8 letter)
    return text.substr(0, end) + "..";
}

// The menu's script this level was started from ("play_menu.as"), without its folders
string PauseMenuBefore() {
    array<string>@ parts = GetMenuBehindLevel().split("/");
    return parts.length() > 0 ? parts[parts.length() - 1] : "";
}

string PauseCampaignMenu() {
    string campaign_id = GetCurrCampaignID();
    if(campaign_id == "") return "";
    array<string>@ parts = GetCampaign(campaign_id).GetMenuScript().split("/");
    return parts.length() > 0 ? parts[parts.length() - 1] : "";
}

string PauseKind() {
    if(Online_IsActive()) {
        string who = Online_IsClient() ? "guest" : "host";
        return (Online_LobbyInCamp() ? "camp_" : "game_") + who;
    }
    if(PauseMenuBefore() == "multiplayer_menu.as") return "dressing";
    return EditorModeActive() ? "editor" : "single";
}

JSONValue PauseLobby() {
    JSON j;
    string text = Online_LobbyJson();
    if(text == "" || !j.parseString(text)) return JSONValue();
    return j.getRoot();
}

class PausePlayer {
    string name;
    string tags;
    int ping;
}

array<PausePlayer@> PausePlayers() {
    array<PausePlayer@> players;
    JSONValue lobby = PauseLobby();
    if(lobby.isObject() && lobby["roster"].size() > 0) {
        JSONValue roster = lobby["roster"];
        int own = Online_GetOwnPlayerID();
        for(uint i = 0; i < roster.size(); ++i) {
            PausePlayer p;
            p.name = roster[i]["name"].asString();
            p.ping = roster[i]["host"].asBool() ? -1 : roster[i]["ping"].asInt();
            if(roster[i]["host"].asBool()) p.tags = "Host";
            else if(roster[i]["spectator"].asBool()) p.tags = "Watching";
            if(roster[i]["id"].asInt() == own) p.tags = p.tags == "" ? "You" : "You, " + p.tags;
            players.insertLast(p);
        }
        return players;
    }
    array<PlayerState> states = GetPlayerStates();
    for(uint i = 0; i < states.length(); ++i) {
        PausePlayer p;
        p.name = states[i].playername;
        p.ping = states[i].ping;
        players.insertLast(p);
    }
    return players;
}

// Everyone but us
int PauseOthers() {
    return Online_IsActive() ? max(0, int(PausePlayers().length()) - 1) : 0;
}

string PauseTitle(const string &in kind) {
    if(pause_page == "restart") return "Restart?";
    if(pause_page == "camp") return "Back to camp?";
    if(pause_page == "end") return kind == "camp_host" ? "Close camp?" : "End session?";
    if(kind.findFirst("camp_") == 0) return "Camp";
    if(kind == "dressing") return "Your character";
    if(kind == "editor") return "Level editor";
    if(kind == "single") return "Paused";
    string mode = PauseLobby()["card"]["mode"].asString();
    return mode == "arena" ? "Arena" : mode == "build" ? "Building" : mode == "story" ? "Story" : "Online game";
}

// The level we're in, as its campaign calls it
string PauseLevel() {
    string id = GetCurrLevelID();
    string campaign_id = GetCurrCampaignID();
    if(id != "" && campaign_id != "") {
        Campaign campaign = GetCampaign(campaign_id);
        array<ModLevel>@ campaign_levels = campaign.GetLevels();
        for(uint i = 0; i < campaign_levels.length(); ++i) {
            if(campaign_levels[i].GetID() == id) return campaign.GetTitle() + ": " + campaign_levels[i].GetTitle();
        }
    }
    return GetCurrLevelName();
}

// "Overgrowth Story: Slaver Path" on two lines (the first not when the title says it already)
void PauseLevelLines(array<string>@ lines, const string &in name, const string &in title) {
    int colon = name.findFirst(": ");
    if(colon < 0) {
        if(name != "") lines.insertLast(name);
        return;
    }
    string campaign = name.substr(0, colon);
    if(campaign != title) lines.insertLast(campaign);
    lines.insertLast(name.substr(colon + 2));
}

array<string> PauseLines(const string &in kind) {
    array<string> lines;
    int others = PauseOthers();
    string them = others == 1 ? "the other player" : "all " + others + " other players";
    if(pause_page == "restart") {
        lines.insertLast("The level starts again");
        lines.insertLast("for you and " + them + ".");
    } else if(pause_page == "camp") {
        lines.insertLast("The game ends here. You and");
        lines.insertLast(them + " go back to the fire.");
    } else if(pause_page == "end") {
        lines.insertLast(others == 1 ? "The other player is sent" : "All " + others + " other players are sent");
        lines.insertLast("back to the main menu.");
    } else if(Online_IsActive()) {
        JSONValue card = PauseLobby()["card"];
        string title = card["title"].asString();
        if(kind.findFirst("camp_") == 0) {
            if(title == "") lines.insertLast("Nothing chosen yet");
            else {
                PauseLevelLines(lines, title, "");
                lines[0] = "Next: " + lines[0];
            }
        } else {
            PauseLevelLines(lines, title == "" ? PauseLevel() : title, PauseTitle(kind));
            lines.insertLast("*The game keeps running");
        }
    } else if(kind != "dressing") {
        PauseLevelLines(lines, PauseLevel(), "");
        if(kind == "single" && GetCurrCampaignID() != "") {
            lines.insertLast("*Difficulty: " + GetConfigValueString("difficulty_preset"));
        }
    }
    return lines;
}

void PauseButton(IMDivider@ column, const string &in text, const string &in message, const string &in icon) {
    AddButton(text, column, icon, button_background_diamond, true, kPauseButton, 40.0f, move_button_background, IMMessage(message));
}

// The buttons, in order; how many (the panel's height)
int PauseButtons(IMDivider@ column, const string &in kind) {
    array<string> texts, messages, icons;
    if(pause_page != "") {
        texts = {pause_page == "restart" ? "Restart" : pause_page == "camp" ? "Back to camp" : kind == "camp_host" ? "Close camp" : "End session", "Cancel"};
        messages = {"pause_" + pause_page + "_yes", "pause_cancel"};
        icons = {pause_page == "end" ? exit_icon : retry_icon, close_icon};
    } else {
        bool online = Online_IsActive();
        texts.insertLast("Resume");
        messages.insertLast("pause_resume");
        icons.insertLast(forward_chevron);
        // (building: it would load the level as it was saved, over everyone's work)
        if(kind == "single" || kind == "editor" || (kind == "game_host" && !Online_BuildMode())) {
            texts.insertLast("Restart level");
            messages.insertLast("pause_restart");
            icons.insertLast(retry_icon);
        }
        if(kind == "game_host" && Online_LobbyIsHost()) {
            texts.insertLast("Back to camp");
            messages.insertLast("pause_camp");
            icons.insertLast(play_icon);
        }
        // (cheats_menu.as; a guest's cheats: if the host allows any)
        bool level_open = kind == "single" || kind == "editor" || kind == "game_host";
        if(level_open || (kind == "game_guest" && StorageHasInt32("cheats_allowed") && StorageGetInt32("cheats_allowed") != 0)) {
            texts.insertLast("Cheats");
            messages.insertLast("pause_cheats");
            icons.insertLast(mods_icon);
        }
        if(level_open) {
            texts.insertLast("Weather");
            messages.insertLast("pause_weather");
            icons.insertLast(EditorEnabled() ? arrow_icon : media_icon);
        }
        if(online && Online_HasFriendInviteOverlay()) {
            texts.insertLast("Invite friends");
            messages.insertLast("pause_invite");
            icons.insertLast(online_icon);
        }
        if(EditorEnabled() && kind.findFirst("camp_") != 0 && kind != "dressing") {
            texts.insertLast("Media mode");
            messages.insertLast("pause_media");
            icons.insertLast(media_icon);
        }
        texts.insertLast("Settings");
        messages.insertLast("pause_settings");
        icons.insertLast(settings_icon);
        if(!online) {
            // The menu this level was started from, by its name
            string before = PauseMenuBefore();
            string name = before == "" || before == "mainmenu.as" ? "" : before == "play_menu.as" ? "Singleplayer" :
                before == "custom_levels.as" ? "Custom levels" : kind == "dressing" ? "Multiplayer" :
                before == PauseCampaignMenu() ? "Level select" : "Previous menu";
            if(name != "") {
                texts.insertLast(name);
                messages.insertLast("pause_menu_before");
                icons.insertLast(kind == "dressing" ? online_icon : play_icon);
            }
            if(kind != "dressing") {
                texts.insertLast("Main menu");
                messages.insertLast("pause_main_menu");
                icons.insertLast(exit_icon);
            }
        } else {
            texts.insertLast(kind == "camp_host" ? "Close camp" : kind == "camp_guest" ? "Leave camp" :
                             kind == "game_host" ? "End session" : "Leave game");
            messages.insertLast(Online_IsClient() ? "pause_leave" : "pause_end");
            icons.insertLast(exit_icon);
        }
    }
    pause_offered = "";
    for(uint i = 0; i < texts.length(); ++i) {
        PauseButton(column, texts[i], messages[i], icons[i]);
        pause_offered += (i > 0 ? ", " : "") + texts[i];
    }
    return texts.length();
}

// (content: the height of what it holds. The picture is empty at its sides, about a tenth
// each, and runs to a point below: both are outside the content)
IMContainer@ PausePanel(float width, float content, const string &in title, IMDivider@ column) {
    float height = (kPauseTop + content + 20.0f) / 0.84f;
    IMContainer panel(width, height);
    panel.setAlignment(CACenter, CATop);
    IMImage ink("Textures/ui/menus/main/inGameMenu-bg.png");
    float ink_width = width / 0.82f;
    ink.setSize(vec2(ink_width, height));
    ink.setColor(kPauseInk);
    ink.setClip(false);
    panel.addFloatingElement(ink, "ink", vec2((width - ink_width) * 0.5f, 0.0f), 0);
    IMContainer head(width + 40.0f, 130.0f);
    head.setAlignment(CACenter, CACenter);
    IMImage brush(brushstroke_background);
    brush.setSize(vec2(width + 40.0f, 130.0f));
    brush.setColor(button_background_color);
    brush.setClip(false);
    head.addFloatingElement(brush, "brush", vec2(0.0f), 1);
    IMText head_text(title, button_font);
    head_text.setZOrdering(3);
    head.setElement(head_text);
    panel.addFloatingElement(head, "head", vec2(-20.0f, 25.0f), 2);
    column.setZOrdering(3);
    panel.addFloatingElement(column, "column", vec2(0.0f, kPauseTop), 3);
    return panel;
}

IMContainer@ PausePlayerList() {
    array<PausePlayer@> players = PausePlayers();
    int shown = min(kPauseMaxPlayers, int(players.length()));
    IMDivider column("players", DOVertical);
    for(int i = 0; i < shown; ++i) {
        IMContainer row(kPausePlayersWidth, 66.0f);
        row.setAlignment(CALeft, CACenter);
        string name = PauseCut(players[i].name, 20);
        IMText name_text(name, PauseFont(name, pause_name_font));
        row.addFloatingElement(name_text, "name", vec2(45.0f, 8.0f), 4);
        if(players[i].tags != "") {
            IMText tags(players[i].tags, pause_tag_font);
            row.addFloatingElement(tags, "tags", vec2(450.0f, 14.0f), 4);
        }
        if(players[i].ping >= 0) {
            IMText ping(players[i].ping + " ms", pause_note_font);
            row.addFloatingElement(ping, "ping", vec2(665.0f, 16.0f), 4);
        }
        column.append(row);
    }
    string title = players.length() == 1 ? "1 player" : players.length() + " players";
    return PausePanel(kPausePlayersWidth, 66.0f * shown, title, column);
}

// What the menu shows, in one string (not the pings: they change all the time)
string PauseSignature() {
    string kind = PauseKind();
    string s = kind + "|" + pause_page;
    if(Online_IsActive()) {
        array<PausePlayer@> players = PausePlayers();
        for(uint i = 0; i < players.length(); ++i) s += "|" + players[i].name + ":" + players[i].tags;
        s += "|" + PauseLobby()["card"]["title"].asString();
        if(StorageHasInt32("cheats_allowed")) s += "|" + StorageGetInt32("cheats_allowed");
    }
    return s;
}

void AddPauseMenu() {
    string kind = PauseKind();
    // (a question whose answer no longer matters, or can't be given: the buttons again)
    if(pause_page != "" && (PauseOthers() == 0 || Online_IsClient())) pause_page = "";
    pause_shown = PauseSignature();

    imGUI.clear();
    imGUI.setup();
    ResetController();
    category_elements.resize(0);
    @current_item = null;

    IMDivider column("buttons", DOVertical);
    column.setAlignment(CACenter, CATop);
    column.setSizeX(kPauseWidth);
    array<string> lines = PauseLines(kind);
    float lines_height = 0.0f;
    for(uint i = 0; i < lines.length(); ++i) {
        bool note = lines[i].substr(0, 1) == "*";
        string line = PauseCut(note ? lines[i].substr(1) : lines[i], note ? 38 : 32);
        IMContainer row(kPauseWidth, 50.0f);
        row.setAlignment(CACenter, CACenter);
        IMText text(line, PauseFont(line, note ? pause_note_font : pause_line_font));
        text.setZOrdering(4);
        row.setElement(text);
        column.append(row);
        lines_height += 50.0f;
    }
    int buttons = PauseButtons(column, kind);

    IMDivider panels("panels", DOHorizontal);
    panels.setAlignment(CACenter, CACenter);
    panels.append(PausePanel(kPauseWidth, lines_height + 110.0f * buttons, PauseTitle(kind), column));
    if(Online_IsActive()) {
        panels.appendSpacer(110.0f);
        panels.append(PausePlayerList());
    }
    imGUI.getMain().setAlignment(CACenter, CACenter);
    imGUI.getMain().setElement(@panels);
    controller_wraparound = true;
}

void PausePage(const string &in page) {
    pause_page = page;
    AddPauseMenu();
}

// Closed: and the game goes on, also in a level whose own script always has the focus (the
// camp's board, the dressing room: they stayed paused)
void PauseClosed() {
    pause_page = "";
    if(menu_paused) {
        SetPaused(false);
        menu_paused = false;
    }
}

// Players come and go, the session may end, while the menu is open
void UpdatePauseMenu() {
    if(ui_time < pause_next_check) return;
    pause_next_check = ui_time + 0.25f;
    if(PauseSignature() != pause_shown) AddPauseMenu();
}

void PauseRestart() {
    toggle_gui = true;
    if(Online_IsHosting()) {
        OnlineRetry();
    } else {
        level.SendMessage("reset");
    }
}

void PauseBackToCamp() {
    toggle_gui = true;
    Online_LobbyBackToCamp();
    LoadLevel(Online_LobbyCampPath());
}

// A pause menu button; false: not ours (the settings')
bool PauseMessage(const string &in name) {
    if(name.findFirst("pause_") != 0) return false;
    bool ask = PauseOthers() > 0;
    if(name == "pause_resume") {
        toggle_gui = true;
    } else if(name == "pause_cancel") {
        PausePage("");
    } else if(name == "pause_restart") {
        if(Online_IsHosting() && ask) PausePage("restart");
        else PauseRestart();
    } else if(name == "pause_restart_yes") {
        PauseRestart();
    } else if(name == "pause_camp") {
        if(ask) PausePage("camp");
        else PauseBackToCamp();
    } else if(name == "pause_camp_yes") {
        PauseBackToCamp();
    } else if(name == "pause_end" && ask) {
        PausePage("end");
    } else if(name == "pause_end" || name == "pause_end_yes" || name == "pause_leave" || name == "pause_main_menu") {
        toggle_gui = true;
        LoadLevel("back_to_main_menu");  // (and the session closes)
    } else if(name == "pause_menu_before") {
        toggle_gui = true;
        LoadLevel("back_to_menu");
    } else if(name == "pause_settings") {
        draw_settings = true;
        ResetController();
        BuildUI("Screen");
    } else if(name == "pause_cheats" || name == "pause_weather") {
        OpenCheatMenu(name == "pause_cheats" ? "Cheats" : "Weather", false);
    } else if(name == "pause_invite") {
        Online_ActivateInviteDialog();
    } else if(name == "pause_media") {
        toggle_gui = true;
        SetMediaMode(true);
        SetGrabMouse(true);
    }
    return true;
}
