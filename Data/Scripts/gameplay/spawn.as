// Who and what the Cheats' spawning makes: a species' looks (Data/Objects/spawn) and its weapons
const array<array<string>> kSpawnVariants = {
    {"guard", "male_rabbit_1", "male_rabbit_2", "male_rabbit_3", "female_rabbit_1", "female_rabbit_2", "female_rabbit_3", "raider_rabbit"},
    {"male_cat", "female_cat", "striped_cat", "fancy_striped_cat"},
    {"lt_dog_big", "lt_dog_female", "lt_dog_male_1", "lt_dog_male_2"},
    {"rat", "female_rat", "hooded_rat"},
    {"male_wolf"}
};

int SpawnPickSpecies(int setting) {
    if(setting >= 0 && setting <= 4) {
        return setting;
    }

    float r = RangedRandomFloat(0.0f, 1.0f);
    return r < 0.35f ? 0 : (r < 0.55f ? 1 : (r < 0.75f ? 2 : (r < 0.9f ? 3 : 4)));
}

string SpawnWeaponPath(int weapon, int species) {
    if(weapon == 8) {
        weapon = rand() % 8;  // mixed: unarmed included
    }

    switch(weapon) {
        case 1: return (species == 2) ? "Data/Items/DogWeapons/DogKnife.xml" : "Data/Items/rabbit_weapons/rabbit_knife.xml";
        case 2: return "Data/Items/DogWeapons/DogSword.xml";
        case 3: return "Data/Items/DogWeapons/DogSpear.xml";
        case 4: return "Data/Items/staffbasic.xml";
        case 5: return "Data/Items/DogWeapons/DogBroadSword.xml";
        case 6: return "Data/Items/DogWeapons/DogHammer.xml";
        case 7: return "Data/Items/Rapier.xml";
    }

    return "";
}
