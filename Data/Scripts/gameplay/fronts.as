// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: weather that changes by itself on the generated maps, run by weather.as. The forecast is the engine's
// (Source/Weather/fronts.h): asked four times a second with "oo_clouds changing <brightness> [the host's minutes]", answered
// "oo_fronts_set <minutes> <rain> <storm> <sun> <wind x> <wind z> <now> <next> <minutes until then>".
// Asked with the season and since when it is (-1: from now on), answered with that at the end: each season has a forecast of its own.
// Config: ow_changes. Online the host's, with its minutes: three more words of "ohl weather".

bool front_changes = true;
bool front_winter = false;     // snow lies, and what the forecast brings is snow (seasons.as)
float front_since = -1.0f;     // the minute from which on it is this season's weather
float front_host_since = -1.0f;
float front_since_first = -1.0f;  // (told once: a session begins in the midst of its weather, sessions.as)
float front_minutes = 0.0f;
float front_rain = 0.0f;
float front_sun = 1.0f;
bool front_storm = false;
vec3 front_wind(0.0f);
float front_ask_next = 0.0f;
float front_light = -1.0f;     // the brightness last told
float front_host_at = -1.0f;   // the host's minutes, not yet passed on

void FrontsInit() {
    StorageSetInt32("weather_live", 0);
    StorageSetInt32("weather_now", 0);
}

bool FrontsRun() {
    return front_changes && weather_live_sky && weather_kind == kWeatherOwn;
}

void FrontsAsk(float light) {
    if(the_time < front_ask_next && light == front_light) {
        return;
    }

    front_ask_next = the_time + 0.25f;
    front_light = light;
    weather_clouds = "changing";  // (any other weather is told again after this)
    string ask = "oo_clouds changing " + light;

    ask += " " + front_host_at + " " + SeasonNow() + " " + (MPClient() ? front_host_since : front_since_first);
    front_host_at = front_since_first = -1.0f;

    level.SendMessage(ask);
}

void FrontsReceive(const string &in message) {
    if(message.length() < 14 || message.substr(0, 14) != "oo_fronts_set ") {
        return;
    }

    array<string> t = MPTokens(message);

    if(t.length() < 10) {
        return;
    }

    front_minutes = atof(t[1]);
    front_rain = atof(t[2]);
    front_storm = atoi(t[3]) != 0;
    float sun = atof(t[4]);
    front_sun = sun >= 0.0f ? sun : weather_sun_going;  // (-1: as it is)
    front_wind = vec3(atof(t[5]), 0.0f, atof(t[6]));
    front_since = t.length() > 10 ? atof(t[10]) : -1.0f;
    // (for the Weather screen: what it is, what comes, in how many minutes)
    StorageSetInt32("weather_now", 1 + atoi(t[7]) + 10 * atoi(t[8]) + 100 * int(atof(t[9]) + 0.5f));
}

// Light and rain as the front brings them here: it takes its own time, this only rounds the steps between two answers
void FrontsEase(int is_paused) {
    if(the_time < weather_began + 4.0f) {
        weather_sun_going = weather_sun_shown = front_sun;
        weather_wet = front_winter ? 0.0f : front_rain;
        weather_white = front_winter ? front_rain : 0.0f;
    } else if(is_paused == 0) {
        weather_sun_going += (front_sun - weather_sun_going) * min(1.0f, time_step / 1.5f);
        weather_sun_shown += (weather_sun_going - weather_sun_shown) * min(1.0f, time_step / 1.5f);
        weather_wet = WeatherToward(weather_wet, front_winter ? 0.0f : front_rain, 10.0f);
        weather_white = WeatherToward(weather_white, front_winter ? front_rain : 0.0f, 7.0f);
    }

    if(front_winter && front_rain > 0.0f) {
        weather_falling = front_storm ? kWeatherBlizzard : kWeatherSnow;
    } else if(front_rain > 0.0f && weather_white <= 0.0f) {
        weather_falling = front_storm ? kWeatherStorm : kWeatherRain;
    }
}
