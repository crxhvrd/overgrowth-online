// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.

// Moving about in the menus with a controller or the arrow keys, included by controller.as (which keeps its
// functions and what is chosen): from a thing to the one that lies next to it on the screen, whatever holds
// them. A menu that is built anew keeps its place. The buttons in use stand at the bottom as icons.

const int kPadA = 0;  // (the engine's ControllerInput, in its order: keyTranslator.h)
const int kPadB = 1;
const int kPadX = 2;
const int kPadY = 3;
const int kPadStart = 8;
const int kPadView = 9;
const int kPadLB = 13;
const int kPadRB = 14;

string pad_kept_message;           // what was chosen, to find it again
string pad_kept_name;
vec2 pad_kept_at(-1.0f);
int pad_wait = 0;                  // updates until what is new has its place on the screen
string pad_first;                  // the message a menu begins on, if not at its top left

// ---- what there is -------------------------------------------------------------------------

void PadCollect(IMElement@ element, array<IMElement@>@ items) {
    if(element is null) return;
    if(element.controllerItem.isActive()) {
        items.insertLast(element);
        return;
    }
    string type = element.getElementTypeName();
    if(type == "Divider") {
        array<IMContainer@>@ containers = cast<IMDivider>(element).getContainers();
        for(uint i = 0; i < containers.length(); ++i) PadCollect(containers[i], items);
    } else if(type == "Container") {
        IMContainer@ container = cast<IMContainer>(element);
        PadCollect(container.getContents(), items);
        array<IMElement@>@ floating = container.getFloatingContents();
        for(uint i = 0; i < floating.length(); ++i) PadCollect(floating[i], items);
    }
}

IMElement@ PadPopup() {
    array<IMElement@>@ floating = imGUI.getMain().getFloatingContents();
    for(uint i = 0; i < floating.length(); ++i) {
        if(floating[i].getName() == "ingame_popup") return floating[i];
    }
    return null;
}

array<IMElement@>@ PadItems() {
    array<IMElement@> items;
    if(current_controller_item_state == kSubmenuControllerItems) {
        for(uint i = 0; i < sub_controller_items.length(); ++i) {
            if(PadAttached(sub_controller_items[i])) items.insertLast(sub_controller_items[i]);
        }
        if(items.length() > 0) return items;
    }
    IMElement@ popup = PadPopup();
    if(popup !is null) {
        PadCollect(popup, items);
        return items;
    }
    PadCollect(imGUI.getHeader(), items);
    PadCollect(imGUI.getMain(), items);
    PadCollect(imGUI.getFooter(), items);
    return items;
}

// Still part of the menu? (A menu built again leaves the old one's parts behind)
bool PadAttached(IMElement@ element) {
    IMElement@ main = imGUI.getMain();
    IMElement@ header = imGUI.getHeader();
    IMElement@ footer = imGUI.getFooter();
    IMElement@ at = element;
    for(int i = 0; i < 40 && at !is null; ++i) {
        if(at is main || at is header || at is footer) return true;
        @at = at.getParent();
    }
    return false;
}

vec2 PadSize(IMElement@ element) {
    return vec2(max(1.0f, element.getSizeX()) * screenMetrics.GUItoScreenXScale, max(1.0f, element.getSizeY()) * screenMetrics.GUItoScreenYScale);
}

string PadMessage(IMElement@ element) {
    IMMessage@ message = element.controllerItem.getMessage();
    if(message is null) @message = element.controllerItem.getMessageLeft();
    if(message is null) return "";
    string all = message.name;
    for(int i = 0; i < message.numStrings(); ++i) all += "|" + message.getString(i);
    for(int i = 0; i < message.numInts(); ++i) all += "|" + message.getInt(i);
    return all;
}

void PadKeep() {
    if(current_item is null) return;
    pad_kept_message = PadMessage(current_item);
    pad_kept_name = current_item.getName();
    pad_kept_at = current_item.getScreenPosition();
}

void PadForget() {
    pad_kept_message = "";
    pad_kept_name = "";
    pad_kept_at = vec2(-1.0f);
}

// Nothing chosen, or it is gone: the same thing in the new menu, else the nearest to where it was, else the first
void PadFind() {
    if(pad_wait > 0) {
        --pad_wait;
        return;
    }
    array<IMElement@>@ items = PadItems();
    IMElement@ best = null;
    float best_score = 1.0e20f;
    bool placed = false;
    for(uint i = 0; i < items.length(); ++i) {
        vec2 at = items[i].getScreenPosition();
        if(at.x != 0.0f || at.y != 0.0f) placed = true;
        float score;
        string message = PadMessage(items[i]);
        if(pad_kept_at.x >= 0.0f) {
            score = length(at - pad_kept_at);
            if(pad_kept_message != "" && message == pad_kept_message) score -= 1.0e6f;
            else if(pad_kept_name != "" && items[i].getName() == pad_kept_name) score -= 1.0e5f;
        } else {
            score = at.y + at.x;
            if(pad_first != "" && message == pad_first) score -= 1.0e6f;
        }
        if(score < best_score) {
            best_score = score;
            @best = items[i];
        }
    }
    if(best is null || !placed) return;
    current_item_locked = false;
    SetItemActive(best);
    PadKeep();
}

// ---- from one to the next --------------------------------------------------------------------

bool PadMove(Direction direction) {
    array<IMElement@>@ items = PadItems();
    vec2 from = current_item.getScreenPosition();
    vec2 size = PadSize(current_item);
    bool vertical = direction == Direction::UP || direction == Direction::DOWN;
    float way = direction == Direction::DOWN || direction == Direction::RIGHT ? 1.0f : -1.0f;
    IMElement@ best = null;
    IMElement@ other_end = null;
    float best_score = 1.0e20f, end_score = 1.0e20f;
    for(uint i = 0; i < items.length(); ++i) {
        if(items[i] is current_item) continue;
        vec2 at = items[i].getScreenPosition();
        vec2 s = PadSize(items[i]);
        // along: how far its middle is that way; aside: how far apart they are across, 0 if they overlap
        float along = vertical ? (at.y + s.y * 0.5f) - (from.y + size.y * 0.5f) : (at.x + s.x * 0.5f) - (from.x + size.x * 0.5f);
        float aside = vertical ? max(at.x - (from.x + size.x), from.x - (at.x + s.x)) : max(at.y - (from.y + size.y), from.y - (at.y + s.y));
        float middle = vertical ? abs((at.x + s.x * 0.5f) - (from.x + size.x * 0.5f)) : abs((at.y + s.y * 0.5f) - (from.y + size.y * 0.5f));
        float left_edge = vertical ? abs(at.x - from.x) : abs(at.y - from.y);
        float step = 0.25f * min(vertical ? size.y : size.x, vertical ? s.y : s.x);  // (side by side isn't above)
        aside = max(0.0f, aside);
        float across = 3.0f * aside + 0.1f * min(middle, left_edge);
        if(along * way > step) {
            if(!vertical && aside > 0.6f * size.y) across += 2000.0f;  // (left and right stay in their row if they can)
            float score = along * way + across;
            if(score < best_score) {
                best_score = score;
                @best = items[i];
            }
        } else if(along * way < -step && aside == 0.0f && vertical) {
            float score = along * way + across;
            if(score < end_score) {
                end_score = score;
                @other_end = items[i];
            }
        }
    }
    if(best is null && controller_wraparound) @best = other_end;
    if(best is null) return false;
    DeactivateCurrentItem();
    SetItemActive(best);
    PadKeep();
    return true;
}

// ---- the buttons in use --------------------------------------------------------------------

string PadButton(int input) {
    return ControllerIcon(input);
}

// A key's name as the menus write it ("Enter"), for the controller
string PadKeyName(const string &in key) {
    if(key == "Enter") return PadButton(kPadA);
    if(key == "Esc") return PadButton(kPadB);
    if(key == "Tab") return PadButton(kPadY);
    if(key == "LB RB") return PadButton(kPadLB) + " " + PadButton(kPadRB);
    if(key == "R") return PadButton(kPadY);
    if(key == "Menu") return PadButton(kPadStart);
    return "";
}

int pad_shown_kind = -1;  // the row at the bottom: 0 keys, 1 Xbox, 2 PlayStation

int PadShownKind() {
    return UsingController() ? ControllerKind(-1) : 0;
}

IMContainer@ pad_keys_screen = null;
array<string> pad_keys;

// Every update of a menu: another device in the hand, another row at the bottom
void PadUpdateKeys() {
    int kind = PadShownKind();
    if(kind == pad_shown_kind) {
        if(pad_keys_screen is null && kind != 0 && pad_wait == 0) {  // (a menu built again: its own row is gone)
            array<IMElement@>@ floating = imGUI.getMain().getFloatingContents();
            bool there = false;
            for(uint i = 0; i < floating.length(); ++i) there = there || floating[i].getName() == "ink_keys";
            if(!there) PadDefaultKeys();
        }
        return;
    }
    pad_shown_kind = kind;
    if(pad_keys_screen !is null) {
        if(PadAttached(pad_keys_screen)) {
            pad_keys_screen.removeElement("ink_keys");
            array<string> keys = pad_keys;
            InkKeys(pad_keys_screen, keys);
            return;
        }
        @pad_keys_screen = null;
    }
    imGUI.getMain().removeElement("ink_keys");
    if(kind != 0) PadDefaultKeys();
}

// A menu without such a row: one for the controller
void PadDefaultKeys() {
    array<string> keys = {"Enter", "Select", "Esc", "Back"};
    InkKeys(imGUI.getMain(), keys, false);
}
