//-----------------------------------------------------------------------------
//           Name: gameplay/cheat_lists.as
//    Description: What the Cheats and Weather screens (cheats_menu.as, in the
//                 level's pause menu) and what runs them (cheats.as, weather.as
//                 in the gameplay layer) both know. No state: they are two
//                 scripts, each with its own copy.
//-----------------------------------------------------------------------------

bool CfgBool(const string &in key, bool fallback) {
    return ConfigHasKey(key) ? GetConfigValueBool(key) : fallback;
}

float CfgFloat(const string &in key, float fallback) {
    return ConfigHasKey(key) ? GetConfigValueFloat(key) : fallback;
}

int CfgInt(const string &in key, int fallback) {
    return ConfigHasKey(key) ? GetConfigValueInt(key) : fallback;
}

// What a cheat belongs to: the host allows its players none, or some of these
const int kCheatProtection = 1;
const int kCheatStrength = 2;
const int kCheatMovement = 4;
const int kCheatLooks = 8;
const int kCheatAll = 15;
const array<string> kCheatWho = {"Only you, the host", "Everyone", "Players you choose"};

const array<string> kCheatWeaponNames = {"Knife", "Throwing knife", "Sword", "Rapier", "Spear", "Staff", "Big sword",
    "Hammer", "Glaive", "Bastard sword", "Main gauche"};

const array<string> kCheatSpecies = {"Random", "Rabbit", "Cat", "Dog", "Rat", "Wolf"};
const array<string> kCheatSides = {"Enemy", "Ally"};
const array<string> kCheatAIs = {"As the difficulty", "Classic AI"};
const array<string> kCheatSpawnWeapons = {"None", "Knife", "Sword", "Spear", "Staff", "Big sword", "Hammer", "Rapier", "Mixed"};

// Stock characters by species (Data/Characters), without the wounded and
// story-pose variants; name|file
const array<string> kSkinSpecies = {"Rabbit", "Cat", "Dog", "Rat", "Wolf"};
const array<array<string>> kSkins = {
    {"Turner|turner", "Pale Turner|pale_turner", "Rabbit 1|male_rabbit_1", "Rabbit 2|male_rabbit_2", "Rabbit 3|male_rabbit_3",
        "Female rabbit 1|female_rabbit_1", "Female rabbit 2|female_rabbit_2", "Female rabbit 3|female_rabbit_3",
        "Raider|raider_rabbit", "Guard|guard", "Guard 2|guard2", "Base guard|base_guard", "Heavy|heavy", "Heavy 2|heavy2",
        "Commander|commander", "Mook 1|mook1", "Mook 2|mook2", "Mook 3|mook3", "Mook 4|mook4", "Mook 5|mook5",
        "Mook 1 (winter)|mook1winter", "Mook 3 (winter)|mook3winter", "Civilian|civ", "Pale civilian|pale_rabbit_civ",
        "Ancient|ancient", "Ancient (female)|femaleancient", "Bijou|bijou", "Bijou (fine)|bijou_fine", "Jairo|jairo",
        "Donatas|donatas", "Gunk|gunk", "Reaper|reaper", "Beetle|beetle", "Ghost|ghost", "Ghost (armour)|ghostheavyarmor",
        "Rabbot|rabbot"},
    {"Cat|cat", "Male cat|male_cat", "Female cat|female_cat", "Striped cat|striped_cat", "Fancy striped cat|fancy_striped_cat",
        "Cobus|cobus", "Drika|drika", "Ferdi|ferdi", "Ouranian hand|ouranian_hand"},
    {"Dog soldier|dog_soldier", "Big dog|lt_dog_big", "Female dog|lt_dog_female", "Dog 1|lt_dog_male_1", "Dog 2|lt_dog_male_2"},
    {"Rat|rat", "Female rat|female_rat", "Hooded rat|hooded_rat"},
    {"Wolf|wolf", "Male wolf|male_wolf"}
};

string SkinName(int species, int index) {
    return kSkins[species][index].split("|")[0];
}

string SkinPath(int species, int index) {
    return "Data/Characters/" + kSkins[species][index].split("|")[1] + ".xml";
}

enum WeatherKind {
    kWeatherOwn,
    kWeatherCloudy,
    kWeatherRain,
    kWeatherStorm,
    kWeatherSnow,
    kWeatherBlizzard,
    kWeatherClear,
    kWeatherHeaps,
    kWeatherTowers,
    kWeatherOvercast,
    kWeatherMist
}

const array<string> kWeatherNames = {"The level's own", "Cloudy", "Rain", "Storm", "Snow", "Blizzard", "Clear sky", "Fair weather", "Towering clouds", "Overcast", "Morning mist"};

// The weather that changes by itself (Source/Weather/fronts.h, Name)
const array<string> kFrontNames = {"fair", "high ice clouds", "overcast", "rain", "broken clouds", "towering clouds", "a storm", "clearing up"};

// "06:30"
string WeatherClock(float hour) {
    int minutes = int(hour * 60.0f + 0.5f) % (24 * 60);
    int h = minutes / 60;
    int m = minutes % 60;
    return (h < 10 ? "0" : "") + h + ":" + (m < 10 ? "0" : "") + m;
}
