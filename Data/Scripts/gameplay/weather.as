//-----------------------------------------------------------------------------
//           Name: gameplay/weather.as
//    Description: Weather and time of day, run by the level hook
//                 (gameplay.as). Off by default: the level's own sky.
//                 Time of day moves the sun along an arc through the level's
//                 own noon direction (a moon at night) and sets its colour,
//                 the ambient light and the sky's tint from the level's own
//                 values. Weather dims the sky and adds rain, snow or a storm
//                 around the camera, with the game's own particles and sounds
//                 (as hotspots/rain.as and snow.as do). The Overgrowth Online
//                 build also swaps the sky itself for one of the game's own
//                 (a sunset, the night, storm clouds: "oo_sky <dome>", answered
//                 "oo_sky_set"); the stock game only tints the level's sky.
//                 On a generated map the sky is a live one (Source/Graphics/
//                 clouds.h): the weather then sets its clouds instead
//                 ("oo_clouds <...>", answered "oo_clouds_set"), or it
//                 changes by itself (fronts.as).
//                 Never in the editor, so a level is never saved with it.
//                 Online the host's: "ohl weather <time on> <hour> <time runs>
//                 <day minutes> <kind> <amount> <changes> <minutes>
//                 <winter> <year> <year runs> <days a season> <season's
//                 weather since> <the moon's age>" every 2 s (the year: seasons.as).
//                 Config: ow_time_on, ow_hour, ow_time_runs, ow_day_minutes,
//                 ow_kind, ow_amount.
//-----------------------------------------------------------------------------

// The level's own sky, read once
bool weather_base_read = false;
vec3 weather_base_sun_pos;
vec3 weather_base_sun_col;
vec3 weather_base_tint;
float weather_base_ambient = 1.0f;
bool weather_applied = false;   // the sky is ours (put back when off)
bool weather_sky_swaps = false; // this build swaps the sky dome ("oo_sky_set" came back)
bool weather_live_sky = false;  // the clouds are real ones ("oo_clouds_set" came back)
string weather_clouds = "";     // what we last asked of them

// What a change of weather has come to so far (under the live sky; its clouds take 30 s, Source/Graphics/clouds.cpp)
float weather_sun_going = 1.0f, weather_sun_shown = 1.0f;  // how much of the sun is left (eased twice: no start, no stop)
float weather_began = 0.0f;  // when the level's sky was read
float weather_wet = 0.0f;   // the rain and the snow, 0 none .. 1 all of it
float weather_white = 0.0f;
int weather_falling = kWeatherRain;  // the kind that falls, until it has stopped
string weather_dome = "";       // the dome we asked for last ("": none yet, "own": the level's)

// The settings in use (ours, or the host's online)
bool weather_time_on = false;
float weather_hour = 12.0f;
float weather_hour_cfg = -1.0f;  // ow_hour as we last read or wrote it
bool weather_own_clock = false;  // no hour chosen, and the level has a clock of its own (its parameter "Hour": the camp by the lake; or one drawn, sessions.as)
// The sky's own hour, which travels to that one: the sun never jumps (WeatherTurn)
float weather_hour_seen = 12.0f;
float weather_hour_speed = 0.0f;  // hours a second
float weather_time_in = 0.0f;     // 0 the level's own sun .. 1 the hour's
bool weather_time_runs = false;
float weather_day_minutes = 24.0f;
int weather_kind = kWeatherOwn;
float weather_amount = 1.0f;

float weather_read_next = 0.0f;
float weather_save_next = 0.0f;
float weather_net_next = 0.0f;

// Rain, snow, lightning
float weather_rain_debt = 0.0f;
float weather_fall_next = 0.0f;
string weather_fall_told = "";  // the rain as the engine has it (under a live sky it falls there: Source/Weather/)
float weather_snow_debt = 0.0f;
float weather_flake_debt = 0.0f;
vec3 weather_cam_prev;
bool weather_cam_known = false;
int weather_rain_sound = -1;
float weather_rain_gain = 0.0f;
float weather_lightning_at = -100.0f;
float weather_lightning_next = 0.0f;
float weather_thunder_at = -1.0f;
float weather_lightning_far = 0.0f;
vec3 weather_flash_dir;

float WSmooth(float a, float b, float x) {
    float t = max(0.0f, min(1.0f, (x - a) / (b - a)));
    return t * t * (3.0f - 2.0f * t);
}

float WLuma(const vec3 &in c) {
    return c.x * 0.3f + c.y * 0.59f + c.z * 0.11f;
}

string WeatherSummary() {
    string res = weather_time_on ? WeatherClock(weather_hour) + (weather_time_runs ? " (time passes)" : "") : "the level's own time";
    return res + ", " + (FrontsRun() ? "changing weather" : (weather_kind == kWeatherOwn ? "the level's own weather" : kWeatherNames[weather_kind]));
}

// ---- settings ---------------------------------------------------------------------

void WeatherReadSettings() {
    if(MPClient()) {
        return;  // the host's (WeatherReceive)
    }

    weather_time_on = CfgBool("ow_time_on", false);

    if(!weather_time_on && (session_drawn || level.GetScriptParams().HasParam("Hour"))) {
        if(!weather_own_clock) {
            weather_own_clock = true;
            weather_hour = session_drawn ? session_hour : level.GetScriptParams().GetFloat("Hour");
        }
    } else if(weather_own_clock) {
        weather_own_clock = false;
        weather_hour_cfg = -1.0f;
    }

    float hour = max(0.0f, min(24.0f, CfgFloat("ow_hour", 12.0f)));

    if(!weather_own_clock && abs(hour - weather_hour_cfg) > 0.0001f) {  // set in the window (or a new level)
        weather_hour = hour;
        weather_hour_cfg = hour;
    }

    weather_time_runs = CfgBool("ow_time_runs", false);
    weather_day_minutes = max(2.0f, min(120.0f, CfgFloat("ow_day_minutes", 24.0f)));

    if(weather_own_clock) {
        weather_time_on = weather_time_runs = true;
    }

    weather_kind = max(0, min(int(kWeatherNames.length()) - 1, CfgInt("ow_kind", kWeatherOwn)));
    weather_amount = max(0.2f, min(2.0f, CfgFloat("ow_amount", 1.0f)));
    front_changes = CfgBool("ow_changes", true);
    YearReadSettings();
}

void WeatherNetSync() {
    if(MPHost() && the_time >= weather_net_next) {
        weather_net_next = the_time + 2.0f;
        MPToClients("weather " + (weather_time_on ? 1 : 0) + " " + weather_hour + " " + (weather_time_runs ? 1 : 0) + " " +
            weather_day_minutes + " " + weather_kind + " " + weather_amount + " " + (front_changes ? 1 : 0) + " " + front_minutes + " " + (front_winter ? 1 : 0) + YearWords() + " " + moon_age);
    }
}

// Client: the host's weather and time
void WeatherReceive(const string &in message) {
    WeatherSkyReceive(message);

    if(!MPClient() || message.length() < 12 || message.substr(0, 12) != "ohl weather ") {
        return;
    }

    array<string> t = MPTokens(message);

    if(t.length() < 8) {
        return;
    }

    float hour = max(0.0f, min(24.0f, atof(t[3])));
    float apart = abs(hour - weather_hour);
    weather_time_on = atoi(t[2]) != 0;
    weather_time_runs = atoi(t[4]) != 0;
    weather_day_minutes = max(2.0f, min(120.0f, atof(t[5])));
    weather_kind = max(0, min(int(kWeatherNames.length()) - 1, atoi(t[6])));
    weather_amount = max(0.2f, min(2.0f, atof(t[7])));

    if(t.length() >= 10) {
        front_changes = atoi(t[8]) != 0;
        front_host_at = atof(t[9]);
    }

    YearReceive(t, 11);

    if(t.length() > 15) {
        moon_age = max(0.0f, min(1.0f, atof(t[15])));
    }

    // Our clock runs too: take the host's only when it drifted
    if(!weather_time_runs || min(apart, 24.0f - apart) > 0.05f) {
        weather_hour = hour;
    }
}

// ---- every update -------------------------------------------------------------------

void WeatherUpdate(int is_paused) {
    if(!weather_base_read) {
        weather_base_read = true;
        weather_base_sun_pos = GetSunPosition();
        weather_base_sun_col = GetSunColor();
        weather_base_ambient = GetSunAmbient();
        weather_base_tint = GetBaseSkyTint();
        WeatherSetClouds("own");  // (answered where they are)
        weather_began = the_time;
        MoonBegin();
        SessionBegin();
    }

    if(the_time >= weather_read_next || is_paused != 0 || menu_open) {
        weather_read_next = the_time + 0.25f;
        WeatherReadSettings();
        WeatherNetSync();
    }

    if(!weather_live_sky && weather_kind > kWeatherBlizzard) {  // (a sky of pictures has no such clouds: the nearest)
        weather_kind = weather_kind == kWeatherTowers || weather_kind == kWeatherOvercast ? kWeatherCloudy : kWeatherOwn;
    }

    YearUpdate(is_paused);

    if(weather_live_sky) {
        weather_kind = WeatherInSeason(weather_kind, front_winter);
    }

    WeatherTurn();
    WeatherEase(is_paused);
    WeatherTellFall();
    bool active = (weather_time_on || weather_time_in > 0.0f || weather_kind != kWeatherOwn || FrontsRun() || !WeatherSettled()) && !EditorModeActive();

    if(!active) {
        if(weather_applied) {
            WeatherRestore();
        }

        WeatherSetClouds("own");
        weather_sun_going = weather_sun_shown = 1.0f;
        weather_wet = weather_white = 0.0f;

        if(weather_dome != "" && weather_dome != "own") {
            WeatherSetDome("own");
        }

        WeatherRainSound(0.0f);
        weather_cam_known = false;
        return;
    }

    if(is_paused == 0 && weather_time_on && weather_time_runs) {
        weather_hour += time_step * 24.0f / (weather_day_minutes * 60.0f);
        MoonPass(time_step / (weather_day_minutes * 60.0f));

        if(weather_hour >= 24.0f) {
            weather_hour -= 24.0f;
        }

        // The window shows it, and the next level goes on from it
        if(!MPClient() && !weather_own_clock && the_time >= weather_save_next) {
            weather_save_next = the_time + 1.0f;
            SetConfigValueFloat("ow_hour", weather_hour);
            SetConfigValueFloat("ow_moon", moon_age);
            weather_hour_cfg = weather_hour;
        }
    }

    WeatherSky(is_paused);

    if(is_paused == 0) {
        WeatherFall();
    }

    float gain = weather_falling == kWeatherStorm ? 0.55f : 0.35f;
    WeatherRainSound(gain * weather_amount * weather_wet);
}

// The hour seen goes to the hour set, the shorter way round, without a start or a stop (also while the window is open)
void WeatherTurn() {
    if(!weather_live_sky || the_time < weather_began + 4.0f) {
        weather_hour_seen = weather_hour;
        weather_hour_speed = 0.0f;
        weather_time_in = weather_time_on ? 1.0f : 0.0f;
        return;
    }

    if(!weather_time_on && weather_time_in <= 0.0f) {
        weather_hour_seen = 12.0f;  // (the level's own sun: about noon's)
        weather_hour_speed = 0.0f;
        return;
    }

    float to = weather_time_on ? weather_hour : 12.0f;
    float apart = to - weather_hour_seen;
    apart -= floor(apart / 24.0f + 0.5f) * 24.0f;
    float runs = weather_time_on && weather_time_runs ? 24.0f / (weather_day_minutes * 60.0f) : 0.0f;
    const float kQuick = 2.4f, kMost = 5.0f;  // 1 / seconds; hours a second
    float want = max(-kMost, min(kMost, apart * kQuick * 0.5f)) + runs;
    weather_hour_speed += (want - weather_hour_speed) * min(1.0f, time_step * kQuick * 2.0f);

    if(abs(apart) < 0.0005f && abs(weather_hour_speed - runs) < 0.002f) {
        weather_hour_seen = to;  // (there: it stands still, or goes on with the clock)
        weather_hour_speed = runs;
    } else {
        weather_hour_seen += weather_hour_speed * time_step;
        weather_hour_seen -= floor(weather_hour_seen / 24.0f) * 24.0f;
    }

    // (back to the level's own once it is near noon)
    if(weather_time_on || abs(weather_hour_seen - 12.0f) < 3.0f) {
        weather_time_in = WeatherToward(weather_time_in, weather_time_on ? 1.0f : 0.0f, 1.5f);
    }
}

void WeatherTellFall() {
    if(!weather_live_sky) {
        return;
    }

    float rain = float(int(weather_wet * weather_amount * 50.0f + 0.5f)) / 50.0f;
    float snow = float(int(weather_white * weather_amount * (weather_falling == kWeatherBlizzard ? 80.0f : 40.0f) + 0.5f)) / 50.0f;
    string tell = "oo_fall " + rain + " " + (weather_falling == kWeatherStorm ? 1 : 0) + " " + (weather_kind == kWeatherMist ? 1.0f : SeasonMist()) + " " + snow + " " + (front_winter ? 1 : 0) + " " + float(int(YearNow() * 500.0f)) / 500.0f;

    if(tell != weather_fall_told || the_time >= weather_fall_next) {  // (again now and then: a sky made anew forgets it)
        weather_fall_told = tell;
        weather_fall_next = the_time + 2.0f;
        level.SendMessage(tell);
    }
}

bool WeatherWet(int kind) {
    return kind == kWeatherRain || kind == kWeatherStorm;
}

bool WeatherWhite(int kind) {
    return kind == kWeatherSnow || kind == kWeatherBlizzard;
}

// `v` a little nearer to `to`: all the way in `seconds`
float WeatherToward(float v, float to, float seconds) {
    float most = time_step / seconds;
    return v + max(-most, min(most, to - v));
}

// The light goes with the clouds; rain and snow wait for them to gather, and end before they are gone
void WeatherEase(int is_paused) {
    if(FrontsRun()) {
        FrontsEase(is_paused);
        return;
    }

    float sun_left = 1.0f;
    WeatherClouds(sun_left);
    bool wet = WeatherWet(weather_kind), white = WeatherWhite(weather_kind);

    if(!weather_live_sky || the_time < weather_began + 4.0f) {  // (pictures change at once, and so does the weather a level begins with)
        weather_sun_going = weather_sun_shown = sun_left;
        weather_wet = wet ? 1.0f : 0.0f;
        weather_white = white ? 1.0f : 0.0f;
    } else if(is_paused == 0) {
        weather_sun_going += (sun_left - weather_sun_going) * min(1.0f, time_step / 6.5f);
        weather_sun_shown += (weather_sun_going - weather_sun_shown) * min(1.0f, time_step / 6.5f);
        bool gathered = weather_sun_shown < sun_left + 0.3f;
        weather_wet = WeatherToward(weather_wet, wet && gathered ? 1.0f : 0.0f, 7.0f);
        weather_white = WeatherToward(weather_white, white && gathered ? 1.0f : 0.0f, 7.0f);
    }

    if(wet || white) {
        weather_falling = weather_kind;
    }
}

bool WeatherSettled() {
    return !weather_live_sky || (weather_sun_shown > 0.995f && weather_wet <= 0.0f && weather_white <= 0.0f);
}

void WeatherRestore() {
    SetSunPosition(weather_base_sun_pos);
    SetSunColor(weather_base_sun_col);
    SetSunAmbient(weather_base_ambient);
    SetSkyTint(weather_base_tint);
    weather_applied = false;
}

// The sun (or the moon, 12 hours on) at `hour`: an arc from one side at 6:00
// to the other at 18:00, through the level's own noon direction, 65 degrees
// up at noon. Under a live sky as at 45 degrees from the equator: the time of year moves
// it, high and long in summer, low and short in winter
vec3 WeatherArc(float hour) {
    return SkyArc(hour, weather_live_sky ? SunNorth(year_seen) : 0.0f);
}

// ... and of anything in the sky that stands as far `north` of its equator, highest at the hour 12
vec3 SkyArc(float hour, float north) {
    vec3 noon = weather_base_sun_pos;
    noon.y = 0.0f;

    if(length(noon) < 0.01f) {
        noon = vec3(0.0f, 0.0f, 1.0f);
    }

    noon = normalize(noon);
    vec3 side = normalize(cross(vec3(0.0f, 1.0f, 0.0f), noon));
    float up = weather_live_sky ? 0.7854f : 1.134f;
    vec3 high = noon * cos(up) + vec3(0.0f, 1.0f, 0.0f) * sin(up), pole = vec3(0.0f, 1.0f, 0.0f) * cos(up) - noon * sin(up);
    float t = (hour - 6.0f) / 12.0f * 3.14159265f;
    return normalize((side * -cos(t) + high * sin(t)) * cos(north) + pole * sin(north));
}

// How much of each colour of the sun comes down through the air from a sine of `up` above the horizon (natural_sky.glsl's
// sky_depth and sky_through)
vec3 WeatherAir(float up) {
    const float kEarth = 6360000.0f, kAir = 100000.0f, kFrom = 300.0f;
    up = max(up, 0.0f);
    float at = kEarth + kFrom;
    float far = sqrt(at * at * up * up + (kAir - kFrom) * (2.0f * kEarth + kAir + kFrom)) - at * up;
    float part = far / 16.0f;
    vec3 depth(0.0f);

    for(int i = 0; i < 16; ++i) {
        float t = (float(i) + 0.5f) * part;
        float high = kFrom + t * up + (1.0f - up * up) * t * t / (2.0f * kEarth);
        depth.x += pow(2.71828f, -high / 8000.0f) * part;
        depth.y += pow(2.71828f, -high / 1200.0f) * part;
        depth.z += max(0.0f, 1.0f - abs(high - 25000.0f) / 15000.0f) * part;
    }

    float haze = 0.00000355f * depth.y;
    return vec3(pow(2.71828f, -(0.000005802f * depth.x + haze + 0.00000065f * depth.z)),
                pow(2.71828f, -(0.000013558f * depth.x + haze + 0.00000188f * depth.z)),
                pow(2.71828f, -(0.0000331f * depth.x + haze + 0.000000085f * depth.z)));
}

// The level's own sunlight with the sun as high as that: at its own height, its own
vec3 WeatherSunlight(float up) {
    vec3 now = WeatherAir(up), own = WeatherAir(normalize(weather_base_sun_pos).y);
    vec3 k(now.x / max(own.x, 0.02f), now.y / max(own.y, 0.02f), now.z / max(own.z, 0.02f));
    float luma = max(WLuma(k), 0.001f);
    // (a little less pure than computed, and less dark: eyes get used to it)
    k = mix(k, vec3(luma), 0.22f) * (min(pow(luma, 0.65f), 1.25f) / luma);
    vec3 col = weather_base_sun_col;
    return vec3(col.x * k.x, col.y * k.y, col.z * k.z) * WSmooth(0.0f, 0.07f, up);
}

// 0 day, 1 sunrise or sunset, 2 twilight, 3 night (the level's own time: day)
int WeatherPhase() {
    if(!weather_time_on) {
        return 0;
    }

    float y = WeatherArc(weather_hour).y;
    return y > 0.20f ? 0 : (y > -0.08f ? 1 : (y > -0.22f ? 2 : 3));
}

// The game's own sky for the hour and the weather ("own": the level's)
string WeatherDome() {
    const string kSkies = "Data/Textures/skies/";
    int phase = WeatherPhase();

    if(weather_kind == kWeatherOwn) {
        return phase == 0 ? "own" : kSkies + (phase == 1 ? "CloudySunset.tga" : (phase == 2 ? "dusk.tga" : "full_moon.tga"));
    }

    if(phase >= 2) {
        return kSkies + "blue_overcast.tga";  // any weather at night
    }

    if(weather_kind == kWeatherCloudy) {
        return kSkies + (phase == 1 ? "DarkSunset.tga" : "cloudy2.tga");
    } else if(weather_kind == kWeatherRain) {
        return kSkies + "dark_overcast.tga";
    } else if(weather_kind == kWeatherStorm) {
        return kSkies + "Stormy1.tga";
    }

    return kSkies + "winter_overcast.tga";  // snow, blizzard
}

// Ask the engine for a sky dome (once per change: a change re-bakes the sky)
void WeatherSetDome(const string &in dome) {
    if(dome != weather_dome) {
        weather_dome = dome;
        level.SendMessage("oo_sky " + dome);
    }
}

// The engine's answer: this build swaps skies
void WeatherSkyReceive(const string &in message) {
    if(message == "oo_clouds_set") {
        weather_live_sky = true;
        StorageSetInt32("weather_live", 1);
    }

    FrontsReceive(message);

    if(message.length() > 11 && message.substr(0, 11) == "oo_sky_set ") {
        weather_sky_swaps = true;
    }
}

void WeatherSetClouds(const string &in clouds) {
    if(clouds != weather_clouds) {
        weather_clouds = clouds;
        level.SendMessage("oo_clouds " + clouds);
    }
}

// The live sky's clouds for the weather: cover, kind (0 flat .. 0.5 heaps .. 1 thunderheads), foot in metres, how dark, high
// streaks, wind; and how much of the sun a closed sky leaves (single clouds have their own shadows on the ground: clouds.h)
string WeatherClouds(float &out sun_left) {
    sun_left = 1.0f;

    switch(weather_kind) {
        case kWeatherCloudy: return "0.62 0.42 1200 0.1 0.3 11";
        case kWeatherRain: sun_left = 0.12f; return "1.0 0.15 600 0.85 0 13";
        case kWeatherStorm: sun_left = 0.12f; return "0.88 0.97 750 0.85 0 22";
        case kWeatherSnow: sun_left = 0.30f; return "1.0 0.18 700 0.3 0 8";
        case kWeatherBlizzard: sun_left = 0.20f; return "1.0 0.10 400 0.5 0 26";
        case kWeatherClear: return "0.05 0.40 1500 0 0.35 7";
        case kWeatherHeaps: return "0.34 0.48 1300 0 0.4 9";
        case kWeatherTowers: return "0.42 0.76 1100 0.15 0.4 11";
        case kWeatherOvercast: sun_left = 0.20f; return "0.96 0.20 900 0.35 0 9";
        case kWeatherMist: return "0.20 0.42 1000 0 0.5 3";
    }

    return "own";
}

void WeatherSky(int is_paused) {
    vec3 sun_pos = weather_base_sun_pos;
    vec3 sun_col = weather_base_sun_col;
    vec3 tint = weather_base_tint;
    float ambient = weather_base_ambient;

    if(weather_time_on) {
        vec3 sun = WeatherArc(weather_hour);
        vec3 moon = WeatherArc(weather_hour + 12.0f);
        float bright = max(0.9f, WLuma(weather_base_sun_col));
        float day = WSmooth(-0.25f, 0.15f, sun.y);    // 0 night .. 1 day: about an hour of twilight
        float low = 1.0f - WSmooth(0.0f, 0.40f, sun.y);   // warm near the horizon
        vec3 sun_light = mix(vec3(1.0f, 0.96f, 0.90f), vec3(1.0f, 0.52f, 0.22f), low) * bright * WSmooth(-0.05f, 0.15f, sun.y);
        vec3 moon_light = vec3(0.28f, 0.36f, 0.55f) * 0.35f * bright * WSmooth(-0.05f, 0.25f, moon.y);

        // Whichever is up; both are dark where they cross the horizon
        sun_pos = sun.y >= moon.y ? sun : moon;
        sun_col = sun.y >= moon.y ? sun_light : moon_light;
        ambient = weather_base_ambient * (weather_sky_swaps ? 0.55f + 0.45f * day : 0.30f + 0.70f * day);
        tint = weather_base_tint * mix(vec3(0.05f, 0.07f, 0.13f), mix(vec3(1.0f), vec3(1.0f, 0.50f, 0.30f), low), day);
    }

    if(weather_live_sky) {
        // The sky is computed for the sun's height (also under the horizon), the moon and the clouds, and the ambient light
        // comes from it. The last number says whose light this is: 1 the sun's, 0.05 the moon's
        float sun_left = 1.0f, bright = 1.0f;

        ambient = weather_base_ambient;
        sun_pos = weather_base_sun_pos;
        sun_col = weather_base_sun_col;

        if(weather_time_in > 0.0f) {
            vec3 sun = WeatherArc(weather_hour_seen);
            float high = sun.y, part = WSmooth(0.0f, 1.0f, weather_time_in);
            bright = high >= 0.0f ? 1.0f : 0.05f;
            // (both are dark where they change places)
            vec3 hour_col = high >= 0.0f ? WeatherSunlight(high) : NightLight(weather_hour_seen, high);
            vec3 moon = MoonAt(weather_hour_seen);

            sun_col = mix(weather_base_sun_col, hour_col, part);
            sun_pos = high >= 0.0f ? normalize(mix(normalize(weather_base_sun_pos), sun, part)) : NightFrom(weather_hour_seen, high);
            MoonTell(high >= 0.0f ? sun_pos : sun, moon);
        }

        if(FrontsRun()) {
            FrontsAsk(bright);
        } else {
            WeatherSetClouds(WeatherClouds(sun_left) + " " + bright);
        }

        sun_col *= weather_sun_shown;

        // (its lightning and thunder: Source/Weather/storm.h)

        SetSunPosition(sun_pos);
        SetSunColor(sun_col);
        SetSunAmbient(ambient);
        SetSkyTint(weather_base_tint);
        weather_applied = true;
        return;
    }

    WeatherSetDome(WeatherDome());

    if(weather_sky_swaps && weather_dome != "own") {
        // The game's own sky for the hour and the weather: it brings its
        // colours, so the tint only dims it at night and in rain
        float day = weather_time_on ? WSmooth(-0.25f, 0.15f, WeatherArc(weather_hour).y) : 1.0f;
        float dim = weather_kind == kWeatherStorm ? 0.75f : (weather_kind == kWeatherRain ? 0.85f :
            (weather_kind == kWeatherSnow ? 0.85f : (weather_kind == kWeatherBlizzard ? 0.8f : 1.0f)));
        tint = vec3(max(0.8f, min(1.3f, WLuma(weather_base_tint))) * (0.65f + 0.35f * day) * dim);
    }

    // Weather: less sun, a greyer sky (the sky is bright: it takes a strong
    // tint to show, and less blue than red to turn a blue sky grey; a swapped
    // sky is grey already)
    if(weather_sky_swaps && weather_dome != "own") {
        float sun_k = weather_kind == kWeatherCloudy ? 0.35f : (weather_kind == kWeatherRain ? 0.20f :
            (weather_kind == kWeatherStorm ? 0.10f : (weather_kind == kWeatherSnow ? 0.45f : (weather_kind == kWeatherBlizzard ? 0.25f : 1.0f))));
        sun_col *= sun_k;
    } else if(weather_kind == kWeatherCloudy) {
        sun_col *= 0.35f;
        tint = tint * vec3(0.60f, 0.50f, 0.33f);
    } else if(weather_kind == kWeatherRain) {
        sun_col *= 0.20f;
        ambient *= 0.95f;
        tint = tint * vec3(0.32f, 0.27f, 0.15f);
    } else if(weather_kind == kWeatherStorm) {
        sun_col *= 0.10f;
        ambient *= 0.85f;
        tint = tint * vec3(0.17f, 0.14f, 0.08f);
    } else if(weather_kind == kWeatherSnow) {
        sun_col *= 0.45f;
        ambient *= 1.1f;
        tint = tint * vec3(0.75f, 0.73f, 0.66f);
    } else if(weather_kind == kWeatherBlizzard) {
        sun_col *= 0.25f;
        ambient *= 1.05f;
        tint = tint * vec3(0.55f, 0.54f, 0.50f);
    }

    if(weather_kind == kWeatherStorm) {
        WeatherLightning(is_paused, sun_pos, sun_col, tint, ambient);
    }

    SetSunPosition(sun_pos);
    SetSunColor(sun_col);
    SetSunAmbient(ambient);
    SetSkyTint(tint);
    weather_applied = true;
}

// A flash every 5 to 14 seconds (more often with more rain), thunder after it
// by how far it struck (hotspots/rain.as)
void WeatherLightning(int is_paused, vec3 &inout sun_pos, vec3 &inout sun_col, vec3 &inout tint, float &inout ambient) {
    if(is_paused == 0 && the_time >= weather_lightning_next) {
        weather_lightning_next = the_time + RangedRandomFloat(5.0f, 14.0f) / weather_amount;
        weather_lightning_at = the_time;
        weather_lightning_far = RangedRandomFloat(0.0f, 1.0f);
        weather_thunder_at = the_time + weather_lightning_far * 3.0f;
        weather_flash_dir = normalize(vec3(RangedRandomFloat(-1.0f, 1.0f), RangedRandomFloat(0.5f, 1.0f), RangedRandomFloat(-1.0f, 1.0f)));
    }

    if(weather_thunder_at >= 0.0f && the_time >= weather_thunder_at) {
        weather_thunder_at = -1.0f;
        PlaySoundGroup(weather_lightning_far < 0.3f ? "Data/Sounds/weather/thunder_strike_mike_koenig.xml" :
            "Data/Sounds/weather/tapio/thunder.xml");
        if(UsingController()) ControllerVibrate(0, 0.5f * (1.0f - weather_lightning_far), 0.0f, 1.2f);
    }

    float since = the_time - weather_lightning_at;

    if(since >= 0.0f && since < 0.5f) {
        float flash = (1.0f - since * 2.0f) * (1.0f - weather_lightning_far * 0.6f) * RangedRandomFloat(0.8f, 1.2f) * 2.5f;
        tint = mix(tint, vec3(2.5f), min(1.0f, flash));
        sun_col += vec3(flash * 1.5f);
        sun_pos = weather_flash_dir;
        ambient += flash * 0.5f;
    }
}

// The open sky above `pos` (no roof): rain and snow only fall there
bool WeatherOpenSky(const vec3 &in pos) {
    vec3 top = pos + vec3(0.0f, 40.0f, 0.0f);
    return col.GetRayCollision(pos, top) == top;
}

// Spawn `count` particles of `path` in a box around `center`
void WeatherSpawn(const string &in path, int count, const vec3 &in center, float half_width, float low, float high,
        const vec3 &in vel) {
    for(int i = 0; i < count; ++i) {
        vec3 pos = center + vec3(RangedRandomFloat(-half_width, half_width), RangedRandomFloat(low, high),
            RangedRandomFloat(-half_width, half_width));

        if(WeatherOpenSky(pos)) {
            MakeParticle(path, pos, vel);
        }
    }
}

int WeatherDue(float &inout debt, float per_second) {
    debt += per_second * time_step;
    int count = min(60, int(debt));  // (a long frame doesn't burst)
    debt -= float(int(debt));
    return count;
}

void WeatherFall() {
    vec3 cam = camera.GetPos();
    vec3 cam_vel = weather_cam_known ? (cam - weather_cam_prev) / time_step : vec3(0.0f);
    weather_cam_prev = cam;
    weather_cam_known = true;

    if(length(cam_vel) > 30.0f) {
        cam_vel = vec3(0.0f);  // a cut, not a move
    }

    vec3 wind = weather_falling == kWeatherBlizzard ? vec3(5.0f, 0.0f, 2.0f) :
        (weather_falling == kWeatherStorm ? vec3(2.5f, 0.0f, 1.0f) : vec3(0.8f, 0.0f, 0.3f));

    if(FrontsRun()) {
        wind = front_wind;
    }

    // Mostly in front of the camera, where it is seen
    vec3 ahead = camera.GetFacing();
    ahead.y = 0.0f;
    ahead = length(ahead) > 0.01f ? normalize(ahead) * 5.0f : vec3(0.0f);

    if(weather_wet > 0.0f && !weather_live_sky) {
        float rate = (weather_falling == kWeatherStorm ? 1400.0f : 900.0f) * weather_amount * weather_wet;
        WeatherSpawn("Data/Particles/weather/rain.xml", WeatherDue(weather_rain_debt, rate), cam + ahead + cam_vel * 0.3f, 8.0f,
            1.0f, 8.0f, wind + vec3(0.0f, -15.0f, 0.0f));
    }

    if(weather_white > 0.0f && !weather_live_sky) {  // (under the live sky the engine's: Source/Weather/falling.h)
        float rate = (weather_falling == kWeatherBlizzard ? 700.0f : 300.0f) * weather_amount * weather_white;
        WeatherSpawn("Data/Particles/weather/snow.xml", WeatherDue(weather_snow_debt, rate), cam + ahead + cam_vel, 9.0f, -5.0f,
            9.0f, wind * 0.6f + vec3(0.0f, -0.6f, 0.0f));

        if(weather_falling == kWeatherBlizzard) {
            WeatherSpawn("Data/Particles/heavysnow.xml", WeatherDue(weather_flake_debt, 12.0f * weather_amount * weather_white), cam + cam_vel,
                12.0f, -4.0f, 6.0f, wind * 1.2f);
        }
    }
}

void WeatherRainSound(float gain) {
    if(gain <= 0.0f) {
        if(weather_rain_sound != -1) {
            StopSound(weather_rain_sound);
            weather_rain_sound = -1;
        }

        return;
    }

    if(weather_rain_sound == -1) {
        weather_rain_sound = PlaySoundLoop("Data/Sounds/weather/rain.wav", gain);
        weather_rain_gain = gain;
    } else if(abs(gain - weather_rain_gain) > 0.01f) {
        SetSoundGain(weather_rain_sound, gain);
        weather_rain_gain = gain;
    }
}
