// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: another day every time. Each match on a generated arena, each walk on a generated landscape and each evening in the
// camp draws its own time of day, season, weather and moon (run by weather.as), and from there the day and the weather go on. What is chosen on
// the Weather screen then lasts until that map is left; what was chosen for the other levels waits meanwhile and is there again on the next of
// them. Online the host draws, the others are told as of any weather ("ohl weather").
// Config: ow_random (on), ow_kept (choices wait: ow_kept_<name>).

bool session_drawn = false;
float session_hour = 12.0f;

const array<string> kSessionSwitches = {"ow_time_on", "ow_changes", "ow_year_on", "ow_year_runs"};
const array<string> kSessionNumbers = {"ow_hour", "ow_year", "ow_kind"};

void SessionKeep(bool away) {
    for(uint i = 0; i < kSessionSwitches.length(); ++i) {
        const string name = kSessionSwitches[i], kept = "ow_kept_" + name.substr(3);
        SetConfigValueBool(away ? kept : name, CfgBool(away ? name : kept, name == "ow_changes"));
    }

    for(uint i = 0; i < kSessionNumbers.length(); ++i) {
        const string name = kSessionNumbers[i], kept = "ow_kept_" + name.substr(3);

        if(name == "ow_kind") {
            SetConfigValueInt(away ? kept : name, CfgInt(away ? name : kept, kWeatherOwn));
        } else {
            SetConfigValueFloat(away ? kept : name, CfgFloat(away ? name : kept, name == "ow_hour" ? 12.0f : 1.4f));
        }
    }

    SetConfigValueBool("ow_kept", away);
}

// Once, as the level begins
void SessionBegin() {
    if(MPClient() || EditorModeActive()) {
        return;
    }

    const bool ours = level.GetScriptParams().HasParam("Season");

    if(!ours) {
        if(CfgBool("ow_kept", false)) {
            SessionKeep(false);
        }

        return;
    }

    if(!CfgBool("ow_random", true)) {
        if(CfgBool("ow_kept", false)) {  // (switched off here: what is chosen now is for good)
            SetConfigValueBool("ow_kept", false);
        }

        return;
    }

    if(!CfgBool("ow_kept", false)) {
        SessionKeep(true);
    }

    SetConfigValueBool("ow_time_on", false);
    SetConfigValueBool("ow_year_on", false);
    SetConfigValueBool("ow_year_runs", false);
    SetConfigValueBool("ow_changes", true);
    SetConfigValueInt("ow_kind", kWeatherOwn);

    session_drawn = true;
    year_own = RangedRandomFloat(0.0f, 3.99f);
    StorageSetInt32("weather_year", int(year_own * 100.0f));

    // By day from the first light to the last, one time in eight (a walk, the camp: in five) by night
    const float rises = SunriseAt(year_own), sets = 24.0f - rises;
    const bool night = RangedRandomFloat(0.0f, 1.0f) < (level.GetScriptParams().HasParam("Arena") ? 0.125f : 0.2f);
    session_hour = night ? RangedRandomFloat(sets + 0.8f, 24.0f + rises - 0.8f) : RangedRandomFloat(rises + 0.1f, sets - 0.1f);

    if(session_hour >= 24.0f) {
        session_hour -= 24.0f;
    }

    MoonDraw(night && level.GetScriptParams().HasParam("Arena"), session_hour);

    // Somewhere in that season's forecast: fair, closing, raining or a storm, as often as it has them
    front_host_at = RangedRandomFloat(5.0f, 600.0f);
    front_since_first = 0.0f;
    Log(info, "This session: " + kSeasonNames[SeasonNow()] + " (" + year_own + "), " + WeatherClock(session_hour) + ", minute " + front_host_at + " of its weather, the moon " + moon_age);
}
