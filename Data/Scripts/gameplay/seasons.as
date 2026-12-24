// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the year on the generated maps, run by weather.as. Each map begins in a season of its own (its parameter "Season"); the
// Weather screen can choose another, or let the year go on, so many days a season. The engine has it with the rain ("oo_fall", its last
// word: Source/Weather/season.h) and turns to it in its own time; here are the sun's height, the length of the day, the mist of autumn
// mornings, and who is heard: birds, insects, the quiet of winter.
// Config: ow_year_on, ow_year, ow_year_runs, ow_season_days. Online the host's: four more words of "ohl weather".

bool year_on = false;
float year_at = 1.4f;
float year_cfg = -1.0f;        // ow_year as we last read or wrote it
bool year_runs = false;
float year_days = 3.0f;        // days a season lasts
float year_own = 1.4f;         // the map's
float year_seen = -1.0f;       // the sun's, which goes to that one as the engine's does
float year_save_next = 0.0f;
array<int> life_sounds = {-1, -1, -1, -1, -1};
array<float> life_gains = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
float life_bed = 1.0f, life_bed_told = 1.0f, life_bed_next = 0.0f;  // the level's own <AmbientSounds>: a day's meadow
const array<string> kLifeSounds = {"Data/Sounds/ambient/meadow_morning_birds.wav", "Data/Sounds/ambient/meadow_afternoon_bugs.wav",
    // (night_woods.wav itself is recorded 36 dB softer: not to be heard)
    "Data/Sounds/ambient/night_woods_normalized.wav", "Data/Sounds/ambient/night_snow.wav", "Data/Sounds/ambient/night_swamp_normalized.wav"};

float YearRound(float year) {
    return year - floor(year / 4.0f) * 4.0f;
}

float YearNow() {
    return year_on ? year_at : year_own;
}

int SeasonNow() {
    return max(0, min(3, int(YearNow())));
}

void YearInit() {
    if(level.GetScriptParams().HasParam("Season")) {
        year_own = YearRound(level.GetScriptParams().GetFloat("Season"));
    }

    StorageSetInt32("weather_year", int(year_own * 100.0f));
}

void YearReadSettings() {
    // (the old "Winter" box)
    if(ConfigHasKey("ow_winter") && GetConfigValueBool("ow_winter")) {
        SetConfigValueBool("ow_winter", false);
        SetConfigValueBool("ow_year_on", true);
        SetConfigValueFloat("ow_year", kSeasonTimes[3]);
    }

    year_on = CfgBool("ow_year_on", false);
    float year = YearRound(CfgFloat("ow_year", 1.4f));

    if(abs(year - year_cfg) > 0.0001f) {
        year_at = year;
        year_cfg = year;
    }

    year_runs = CfgBool("ow_year_runs", false);
    year_days = max(1.0f, min(30.0f, CfgFloat("ow_season_days", 3.0f)));
}

string YearWords() {
    return " " + YearNow() + " " + (year_on && year_runs ? 1 : 0) + " " + year_days + " " + front_since;
}

// Client: the host's (from the word `at` on)
void YearReceive(const array<string> &in t, uint at) {
    if(t.length() < at + 4) {
        return;
    }

    float year = YearRound(max(0.0f, atof(t[at])));
    float apart = abs(year - year_at);
    year_runs = atoi(t[at + 1]) != 0;
    year_days = max(1.0f, min(30.0f, atof(t[at + 2])));

    if(!year_on || !year_runs || min(apart, 4.0f - apart) > 0.02f) {
        year_at = year;
    }

    year_on = true;
    front_host_since = atof(t[at + 3]);
}

void YearUpdate(int is_paused) {
    if(is_paused == 0 && year_on && year_runs) {
        year_at = YearRound(year_at + time_step / (weather_day_minutes * 60.0f * year_days));

        if(!MPClient() && the_time >= year_save_next) {
            year_save_next = the_time + 1.0f;
            SetConfigValueFloat("ow_year", year_at);
            year_cfg = year_at;
        }
    }

    float to = YearNow(), ahead = YearRound(to - year_seen);
    front_winter = SeasonNow() == 3;
    StorageSetInt32("weather_year", int(to * 100.0f));

    if(year_seen < 0.0f || the_time < weather_began + 5.0f || ahead > 3.95f || ahead < 0.0005f) {
        year_seen = to;
    } else {
        year_seen = YearRound(year_seen + min(ahead, time_step * min(0.035f, 0.002f + 0.12f * ahead)));  // (season.cpp, TurnYear)
    }

    if(weather_live_sky) {
        LifeSounds(is_paused);
    }
}

// 0 .. 1 .. 0: from `a` up to `b`, from `c` down to `d`
float Between(float a, float b, float c, float d, float x) {
    return WSmooth(a, b, x) * (1.0f - WSmooth(c, d, x));
}

// Cold clear nights after warm days: mist in the hollows until the sun is well up, not every day alike
float SeasonMist() {
    if(!weather_time_on || weather_kind != kWeatherOwn) {
        return 0.0f;
    }

    float much = Between(1.9f, 2.3f, 2.8f, 3.05f, year_seen) + 0.5f * Between(0.0f, 0.15f, 0.3f, 0.6f, year_seen);
    float up = WeatherArc(weather_hour_seen).y;
    float hour = weather_hour_seen < 14.0f ? Between(-0.35f, -0.05f, 0.22f, 0.45f, up) : 0.0f;
    float day = 0.45f + 0.55f * (0.5f + 0.5f * sin(floor(YearNow() * max(1.0f, year_days)) * 12.9898f + 1.0f));
    return float(int(much * hour * day * 0.8f * 20.0f + 0.5f)) / 20.0f;
}

void LifeSounds(int is_paused) {
    float hour = weather_time_on ? weather_hour_seen : 10.5f;
    float up = weather_time_on ? WeatherArc(hour).y : 0.6f;
    float dry = 1.0f - min(1.0f, 1.5f * max(weather_wet, weather_white)), y = year_seen;
    float day = WSmooth(-0.12f, 0.10f, up), night = 1.0f - WSmooth(-0.20f, -0.02f, up);
    float morning = hour < 12.0f ? 1.0f - WSmooth(9.0f, 12.0f, hour) : 0.0f;
    // (loudest in May, next to none after August; the insects from June until the first cold)
    float birds = Between(0.05f, 0.45f, 1.1f, 2.2f, y) * 0.85f + 0.15f * (1.0f - WSmooth(2.3f, 2.9f, y)) * (y > 1.0f ? 1.0f : 0.0f);
    float insects = Between(0.75f, 1.3f, 1.9f, 2.4f, y);
    float crickets = Between(0.3f, 1.1f, 2.0f, 2.8f, y), frogs = level.GetScriptParams().HasParam("Arena") ? 0.0f : Between(0.3f, 0.7f, 1.4f, 2.0f, y);
    float winter = y > 1.5f ? WSmooth(2.8f, 3.1f, y) : 1.0f - WSmooth(0.0f, 0.2f, y);

    LifeSound(0, 0.30f * birds * day * (0.40f + 0.60f * morning) * dry, is_paused);
    LifeSound(1, 0.22f * insects * day * WSmooth(0.15f, 0.45f, up) * dry, is_paused);
    LifeSound(2, 0.17f * crickets * night * dry, is_paused);
    LifeSound(3, (0.05f + 0.11f * winter) * night, is_paused);  // (the night's own air, all that is left in late autumn)
    LifeSound(4, 0.10f * frogs * night * (0.4f + 0.6f * dry), is_paused);

    life_bed += (day * (1.0f - night) - life_bed) * (the_time < weather_began + 1.0f ? 1.0f : min(1.0f, time_step / 3.0f));

    if(abs(life_bed - life_bed_told) > 0.01f || the_time >= life_bed_next) {
        life_bed_told = life_bed;
        life_bed_next = the_time + 2.0f;
        level.SendMessage("oo_day_sounds " + life_bed);
    }
}

void LifeSound(int i, float gain, int is_paused) {
    life_gains[i] += (gain - life_gains[i]) * min(1.0f, time_step / 3.0f);

    if(life_gains[i] < 0.004f) {
        if(life_sounds[i] != -1) {
            StopSound(life_sounds[i]);
            life_sounds[i] = -1;
        }

        return;
    }

    if(life_sounds[i] == -1) {
        life_sounds[i] = PlaySoundLoop(kLifeSounds[i], life_gains[i]);
    } else {
        SetSoundGain(life_sounds[i], life_gains[i]);
    }
}
