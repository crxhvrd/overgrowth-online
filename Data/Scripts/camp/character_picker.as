// Your character, shared by the Multiplayer menu and the camp.
#include "camp/menu_widgets.as"

const array<string> kSpecies = {"Rabbit", "Cat", "Dog", "Rat", "Wolf"};
const array<array<string>> kCharacters = {
    {"Turner|turner", "Pale Turner|pale_turner", "Rabbit 1|male_rabbit_1", "Rabbit 2|male_rabbit_2", "Rabbit 3|male_rabbit_3",
        "Female rabbit 1|female_rabbit_1", "Female rabbit 2|female_rabbit_2", "Female rabbit 3|female_rabbit_3",
        "Raider|raider_rabbit", "Guard|guard", "Guard 2|guard2", "Base guard|base_guard", "Heavy|heavy", "Heavy 2|heavy2",
        "Commander|commander", "Civilian|civ", "Pale civilian|pale_rabbit_civ", "Ancient|ancient",
        "Ancient (female)|femaleancient", "Bijou|bijou", "Jairo|jairo", "Donatas|donatas", "Reaper|reaper", "Ghost|ghost"},
    {"Cat|cat", "Male cat|male_cat", "Female cat|female_cat", "Striped cat|striped_cat", "Fancy striped cat|fancy_striped_cat",
        "Cobus|cobus", "Drika|drika", "Ferdi|ferdi"},
    {"Dog soldier|dog_soldier", "Big dog|lt_dog_big", "Female dog|lt_dog_female", "Dog 1|lt_dog_male_1", "Dog 2|lt_dog_male_2"},
    {"Rat|rat", "Female rat|female_rat", "Hooded rat|hooded_rat"},
    {"Wolf|wolf", "Male wolf|male_wolf"}
};

const array<string> kDyes = {
    "0.09 0.08 0.08", "0.36 0.38 0.40", "0.90 0.86 0.76", "0.40 0.23 0.13",
    "0.72 0.48 0.25", "0.65 0.12 0.08", "0.93 0.60 0.12", "0.22 0.44 0.23",
    "0.12 0.46 0.49", "0.15 0.27 0.60", "0.45 0.23 0.55"
};
FontSetup look_heading("edosz", 46, HexColor("#E3B45A"), true);
FontSetup look_hint("Lato-Regular", 32, HexColor("#CFC5B3"), true);

string CharacterPath(int species, int index) {
    return "Data/Characters/" + kCharacters[species][index].split("|")[1] + ".xml";
}

// Keep existing free-form colours intact until that particular row is changed.
class CharacterPicker {
    int species = 0;
    int pick = -1;
    int page = 0;
    string fur;
    string cloth;
    bool dyeable = true;  // (the shown character has a colour palette: some models' colours are fixed)

    void Load() {
        string path = ConfigHasKey("mp_character") ? GetConfigValueString("mp_character") : "";
        species = 0;
        pick = -1;
        for(uint s = 0; s < kCharacters.length(); ++s) {
            for(uint i = 0; i < kCharacters[s].length(); ++i) {
                if(CharacterPath(s, i) == path) {
                    species = s;
                    pick = i;
                }
            }
        }
        page = max(0, pick) / 8;
        fur = ConfigHasKey("mp_fur") ? GetConfigValueString("mp_fur") : "";
        cloth = ConfigHasKey("mp_cloth") ? GetConfigValueString("mp_cloth") : "";
    }

    void Save() {
        SetConfigValueString("mp_character", pick < 0 ? "" : CharacterPath(species, pick));
        SetConfigValueString("mp_fur", fur);
        SetConfigValueString("mp_cloth", cloth);
        SaveConfig();
    }

    // Only actual edits cause a live avatar update in camp. Paging is local.
    bool Choose(const string &in action, int index) {
        if(action == "page") {
            page = index;
            return false;
        }
        if(action == "species") {
            if(index == (pick < 0 ? -1 : species)) return false;
            species = max(0, index);
            pick = index < 0 ? -1 : 0;
            page = 0;
        } else if(action == "model") {
            if(pick == index) return false;
            pick = index;
        } else {
            string color = index < 0 ? "" : kDyes[index];
            if(action == "fur" && fur != color) fur = color;
            else if(action == "cloth" && cloth != color) cloth = color;
            else return false;
        }
        return true;
    }

    void Colors(vec2 at, string label, string key, string value) {
        Text(label, look_heading, at + vec2(0, 17));
        Button("Original", "look " + key + " -1", at + vec2(210, 0), 250, true, value == "");
        array<string> colors = kDyes;
        if(value != "" && colors.find(value) < 0) colors.insertLast(value);
        for(uint i = 0; i < colors.length(); ++i) {
            array<string>@ parts = colors[i].split(" ");
            if(parts.length() != 3) continue;
            vec2 pos = at + vec2(490 + i*76, 14);
            Panel(pos, vec2(62), colors[i] == value ? HexColor("#E3B45A") : HexColor("#585858"));
            IMImage chip(kInkPlate);
            chip.setSize(vec2(50));
            chip.setColor(vec4(atof(parts[0]), atof(parts[1]), atof(parts[2]), 1.0f));
            if(i < kDyes.length()) {
                chip.addLeftMouseClickBehavior(IMFixedMessageOnClick("look " + key + " " + i), "");
                AddControllerItem(chip, IMMessage("look " + key + " " + i));
            }
            chip.addLeftMouseClickBehavior(button_press_sound, "");
            chip.addMouseOverBehavior(IMMouseOverScale(move_time, 6.0f, inQuartTween), "");
            root.addFloatingElement(chip, key + i, pos + vec2(6), 4);
        }
    }

    void Build(vec2 at) {
        Button("Default", "look species -1", at, 220, true, pick < 0);
        for(uint s = 0; s < kSpecies.length(); ++s)
            Button(kSpecies[s], "look species " + s, at + vec2(235*(s+1), 0), 220, true, pick >= 0 && species == int(s));

        string current = pick < 0 ? "The level's character" : kCharacters[species][pick].split("|")[0];
        Text(current, look_heading, at + vec2(10, 133));
        if(pick < 0) Text("Host plays the hero, guests Turner.", look_hint, at + vec2(10, 190));
        if(pick >= 0 && species == 4) Text("Wolves fight unarmed.", look_hint, at + vec2(10, 190));
        int count = int(kCharacters[species].length());
        if(count > 8) {
            Button("Prev", "look page " + (page-1), at + vec2(885, 127), 180, page > 0);
            Text((page+1) + " / " + ((count+7)/8), look_hint, at + vec2(1090, 151));
            Button("Next", "look page " + (page+1), at + vec2(1210, 127), 180, (page+1)*8 < count);
        }
        for(int i = page*8; i < min(count, (page+1)*8); ++i) {
            Button(kCharacters[species][i].split("|")[0], "look model " + i,
                   at + vec2((i%4)*352, 260 + (i%8/4)*106), 335, true, pick == i);
        }
        if(dyeable) {
            Colors(at + vec2(0, 510), "Fur", "fur", fur);
            Colors(at + vec2(0, 617), "Clothes", "cloth", cloth);
        } else {
            Text("This character's colours are its own: they can't be changed.", look_hint, at + vec2(10, 560));
        }
    }
}

CharacterPicker character_picker;

