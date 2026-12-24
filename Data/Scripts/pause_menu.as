// Overgrowth Online: the pause menu (Esc), included by level.as. One menu for each place it
// opens in, offering only what makes sense there:
//   single      a level alone            Resume, Restart level, Weather and time, Cheats, Settings, the menu before, Main menu
//   editor      the level editor alone   the same and Media mode
//   dressing    Your character           Resume, Settings, Multiplayer
//   camp_host   the camp, its host       Resume, Invite friends, Settings, Close camp
//   camp_guest  the camp, a guest        Resume, Invite friends, Settings, Leave camp
//   game_host   an online game, its host Resume, Restart, Back to camp, Weather and time, Cheats, Invite friends, Settings, End session
//   game_guest  an online game, a guest  Resume, (Cheats,) Invite friends, Settings, Leave game
// What changes the game for other players asks first (pause_page). Online the players are listed.

string pause_page = "";      // "" the buttons, else the question asked: "restart", "camp", "end"
string pause_shown = "";     // what the menu was built from: built again when it changes
string pause_offered = "";   // its buttons, in order (the tests read it)
float pause_next_check = 0.0f;

const float kPauseWidth = 660.0f;         // a button
const float kPausePlayersWidth = 780.0f;  // the list of players
const int kPauseMaxPlayers = 12;

FontSetup PauseFont(const string &in text, FontSetup base) {
    return InkFont(text, base);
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

// The buttons, in order, and what goes between their groups
void PauseButtons(IMDivider@ column, const string &in kind) {
    array<string> texts, messages;  // (a text of "": a gap)
    if(pause_page != "") {
        texts = {pause_page == "restart" ? "Restart" : pause_page == "camp" ? "Back to camp" : kind == "camp_host" ? "Close camp" : "End session", "Cancel"};
        messages = {"pause_" + pause_page + "_yes", "pause_cancel"};
    } else {
        bool online = Online_IsActive();
        texts.insertLast("Resume");
        messages.insertLast("pause_resume");
        // (building: it would load the level as it was saved, over everyone's work)
        if(kind == "single" || kind == "editor" || (kind == "game_host" && !Online_BuildMode())) {
            texts.insertLast("Restart level");
            messages.insertLast("pause_restart");
        }
        if(kind == "game_host" && Online_LobbyIsHost()) {
            texts.insertLast("Back to camp");
            messages.insertLast("pause_camp");
        }
        texts.insertLast("");
        messages.insertLast("");
        // (cheats_menu.as; a guest's cheats: if the host allows any)
        bool level_open = kind == "single" || kind == "editor" || kind == "game_host";
        if(level_open) {
            texts.insertLast("Weather and time");
            messages.insertLast("pause_weather");
        }
        if(level_open || (kind == "game_guest" && StorageHasInt32("cheats_allowed") && StorageGetInt32("cheats_allowed") != 0)) {
            texts.insertLast("Cheats");
            messages.insertLast("pause_cheats");
        }
        if(online && Online_HasFriendInviteOverlay()) {
            texts.insertLast("Invite friends");
            messages.insertLast("pause_invite");
        }
        if(EditorEnabled() && kind.findFirst("camp_") != 0 && kind != "dressing") {
            texts.insertLast("Media mode");
            messages.insertLast("pause_media");
        }
        texts.insertLast("Settings");
        messages.insertLast("pause_settings");
        texts.insertLast("");
        messages.insertLast("");
        if(!online) {
            // The menu this level was started from, by its name
            string before = PauseMenuBefore();
            string name = before == "" || before == "mainmenu.as" ? "" : before == "play_menu.as" ? "Singleplayer" :
                before == "custom_levels.as" ? "Custom levels" : kind == "dressing" ? "Multiplayer" :
                before == PauseCampaignMenu() ? "Level select" : "Previous menu";
            if(name != "") {
                texts.insertLast(name);
                messages.insertLast("pause_menu_before");
            }
            if(kind != "dressing") {
                texts.insertLast("Main menu");
                messages.insertLast("pause_main_menu");
            }
        } else {
            texts.insertLast(kind == "camp_host" ? "Close camp" : kind == "camp_guest" ? "Leave camp" :
                             kind == "game_host" ? "End session" : "Leave game");
            messages.insertLast(Online_IsClient() ? "pause_leave" : "pause_end");
        }
    }
    pause_offered = "";
    for(uint i = 0; i < texts.length(); ++i) {
        if(texts[i] == "") {
            column.appendSpacer(30.0f);
            continue;
        }
        AddButton(texts[i], column, "null", "", true, kPauseWidth, 40.0f, move_button_background, IMMessage(messages[i]));
        pause_offered += (pause_offered != "" ? ", " : "") + texts[i];
    }
}

// Online: who is here, at the right
void PausePlayerList(IMContainer@ screen) {
    array<PausePlayer@> players = PausePlayers();
    int shown = min(kPauseMaxPlayers, int(players.length()));
    const float left = screenMetrics.GUISpace.x - 100.0f - kPausePlayersWidth;
    const float inside = 40.0f;
    IMImage plate(kInkPlate);
    plate.setSize(vec2(kPausePlayersWidth, 150.0f + 66.0f * shown));
    plate.setColor(InkAlpha(kInkDark, 0.72f));
    screen.addFloatingElement(plate, "players_plate", vec2(left, kInkTop), 0);
    IMText title(players.length() == 1 ? "1 player" : players.length() + " players", button_font);
    title.setColor(kInkBone);
    screen.addFloatingElement(title, "players_title", vec2(left + inside, kInkTop + 28.0f), 3);
    for(int i = 0; i < shown; ++i) {
        float top = kInkTop + 118.0f + 66.0f * i;
        string name = PauseCut(players[i].name, 20);
        IMText name_text(name, PauseFont(name, button_font_small));
        screen.addFloatingElement(name_text, "player_name" + i, vec2(left + inside, top + 8.0f), 3);
        if(players[i].tags != "") {
            IMText tags(players[i].tags, ink_note_font);
            tags.setColor(kInkValue);
            screen.addFloatingElement(tags, "player_tags" + i, vec2(left + 445.0f, top + 14.0f), 3);
        }
        if(players[i].ping >= 0) {
            IMText ping(players[i].ping + " ms", ink_note_font);
            screen.addFloatingElement(ping, "player_ping" + i, vec2(left + 650.0f, top + 14.0f), 3);
        }
    }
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

    InkShade(1250.0f);
    IMContainer@ screen = InkScreen();
    string under;
    array<string> lines = PauseLines(kind);
    for(uint i = 0; i < lines.length(); ++i) {
        string line = lines[i].substr(0, 1) == "*" ? lines[i].substr(1) : lines[i];
        under += (i == 0 ? "" : pause_page != "" ? " " : "  -  ") + line;
    }
    InkTitle(screen, PauseTitle(kind), PauseCut(under, 90));

    IMDivider column("buttons", DOVertical);
    column.setAlignment(CALeft, CATop);
    PauseButtons(column, kind);
    screen.addFloatingElement(column, "column", vec2(kInkLeft - kInkIndent, 295.0f), 1);
    if(Online_IsActive()) PausePlayerList(screen);
    array<string> keys = {"Enter", "Select", "Esc", pause_page != "" ? "Cancel" : "Back to the game"};
    InkKeys(screen, keys);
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
