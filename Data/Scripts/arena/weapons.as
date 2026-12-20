// Every weapon of the game for the arenas: its id (the card's "one:<id>"), name, item and kind (the
// picker's column). The oddities are only ever picked by hand, never by the random choices. Items/arena:
// the game's items that come without attacks of their own, with some.
const array<string> kWeaponKinds = {"Knives", "Swords", "Heavy", "Long", "Oddities"};
const int kOddWeapons = 4;

const array<array<string>> kArenaWeapons = {
    {"knife", "Rabbit knife", "Data/Items/rabbit_weapons/rabbit_knife.xml", "0"},
    {"throwing_knife", "Throwing knife", "Data/Items/rabbit_weapons/rabbit_throwing_knife.xml", "0"},
    {"dog_knife", "Dog knife", "Data/Items/DogWeapons/DogKnife.xml", "0"},
    {"main_gauche", "Main gauche", "Data/Items/MainGauche.xml", "0"},
    {"flint_knife", "Flint knife", "Data/Items/flint_knife.xml", "0"},
    {"flint_knife_2", "Flint knife II", "Data/Items/flint_knife_c2.xml", "0"},
    {"cinder_knife", "Cinder knife", "Data/Items/cinderbreathe_weapons/cinderbreatheknife.xml", "0"},
    {"gabenife", "Gabenife", "Data/Items/gabenife.xml", "0"},
    {"sword", "Dog sword", "Data/Items/DogWeapons/DogSword.xml", "1"},
    {"rapier", "Rapier", "Data/Items/Rapier.xml", "1"},
    {"cinder_sword", "Cinder sword", "Data/Items/cinderbreathe_weapons/cinderbreathesword.xml", "1"},
    {"macuahuitl_glass", "Glass macuahuitl", "Data/Items/arena/macuahuitl_glass.xml", "1"},
    {"macuahuitl_metal", "Metal macuahuitl", "Data/Items/arena/macuahuitl_metal.xml", "1"},
    {"big_sword", "Broadsword", "Data/Items/DogWeapons/DogBroadSword.xml", "2"},
    {"bastard", "Bastard sword", "Data/Items/Bastard.xml", "2"},
    {"cinder_broadsword", "Cinder broadsword", "Data/Items/cinderbreathe_weapons/cinderbreathebroadsword.xml", "2"},
    {"hammer", "War hammer", "Data/Items/DogHammer.xml", "2"},
    {"spear", "Spear", "Data/Items/DogWeapons/DogSpear.xml", "3"},
    {"glaive", "Glaive", "Data/Items/DogWeapons/DogGlaive.xml", "3"},
    {"staff", "Staff", "Data/Items/staffbasic.xml", "3"},
    {"rabbit_catcher", "Rabbit catcher", "Data/Items/arena/rabbit_catcher.xml", "3"},
    {"cinder_spear", "Cinder spear", "Data/Items/cinderbreathe_weapons/cinderbreathespear.xml", "3"},
    {"cinder_glaive", "Cinder glaive", "Data/Items/cinderbreathe_weapons/cinderbreatheglaive.xml", "3"},
    {"torch", "Torch", "Data/Items/torch.xml", "4"},
    {"stick", "Stick", "Data/Items/stick.xml", "4"},
    {"awl", "Awl", "Data/Items/arena/awl.xml", "4"},
    {"chisel", "Chisel", "Data/Items/arena/chisel.xml", "4"},
    {"tool_hammer", "Hand hammer", "Data/Items/arena/tool_hammer.xml", "4"},
    {"dog_scabbard", "Dog scabbard", "Data/Items/DogWeapons/DogSwordScabbard.xml", "4"},
    {"cat_scabbard", "Cat scabbard", "Data/Items/cat_weapons/cat_rapier_scabbard.xml", "4"},
    {"cinder_scabbard", "Cinder scabbard", "Data/Items/cinderbreathe_weapons/cinderbreatheswordscabbard.xml", "4"}
};

// The card's choices beside a weapon of the list
const array<array<string>> kWeaponRules = {{"map", "From the map"}, {"none", "None"}, {"random", "Random"},
    {"same", "Random, all alike"}, {"center", "One in the middle"}};

int ArenaWeaponIndex(const string &in gear) {
    string id = gear == "fixed" ? "sword" : gear.findFirst("one:") == 0 ? gear.substr(4) : "";  // (fixed: cards before 0.50.24)
    for(uint i = 0; i < kArenaWeapons.length(); ++i) {
        if(kArenaWeapons[i][0] == id) return i;
    }
    return -1;
}

string WeaponRuleName(const string &in gear) {
    int at = ArenaWeaponIndex(gear);
    if(at >= 0) return kArenaWeapons[at][1];
    for(uint i = 0; i < kWeaponRules.length(); ++i) {
        if(kWeaponRules[i][0] == gear) return kWeaponRules[i][1];
    }
    return kWeaponRules[0][1];
}

// Every kind as likely as the next, so nine knives don't crowd out four heavy weapons
string RandomWeaponPath() {
    string kind = "" + rand() % kOddWeapons;
    array<string> paths;
    for(uint i = 0; i < kArenaWeapons.length(); ++i) {
        if(kArenaWeapons[i][3] == kind) paths.insertLast(kArenaWeapons[i][2]);
    }
    return paths[rand() % int(paths.length())];
}
