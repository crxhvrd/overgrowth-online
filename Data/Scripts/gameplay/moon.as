// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the moon under a live sky, run by weather.as. It goes round the Earth in 29.5 of the game's days: each day it rises some
// 49 minutes later, runs high where the sun runs low, and shows as much of its lit side as the sun gives it (Data/GLSL/moon.glsl). The
// engine is told where both are each frame ("oo_sun": LiveSky::SetSun). Its light on the land follows its phase.
// Config: ow_moon (its age, kept with the hour). Online the host's: the last word of "ohl weather".

const float kMonth = 29.53f;  // days from one new moon to the next
float moon_age = 0.5f;        // 0 new, 0.25 the first quarter, 0.5 full, 0.75 the last quarter

void MoonBegin() {
    moon_age = max(0.0f, min(1.0f, CfgFloat("ow_moon", 0.5f)));
}

void MoonPass(float days) {
    moon_age += days / kMonth;
    moon_age -= floor(moon_age);
}

// How far north it stands, radians: on the sun's own yearly way, as far along it as its age, which it leaves by up to 5 degrees
float MoonNorth() {
    const float along = (year_seen - 1.23f) * 1.5707963f + moon_age * 6.2831853f;
    return 0.4084f * cos(along) + 0.0898f * cos(along + 1.1f);
}

vec3 MoonAt(float hour) {
    return SkyArc(hour - 24.0f * moon_age, MoonNorth());
}

// How much of a full moon's light it gives, as opened eyes have it (measured it is less still: a half moon a tenth)
float MoonPower(float hour) {
    return pow(max(0.0f, 0.5f - 0.5f * dot(WeatherArc(hour), MoonAt(hour))), 1.6f);
}

vec3 MoonLight(float hour, float sun_high) {
    vec3 moon = MoonAt(hour);
    // (one that never gets high gives as much on the ground as one that does; dark where it and the sun change places)
    return vec3(0.34f, 0.40f, 0.50f) * (0.045f * max(0.9f, WLuma(weather_base_sun_col)) * MoonPower(hour) * WSmooth(0.0f, 0.10f, -sun_high) *
        WSmooth(0.03f, 0.25f, moon.y) * 0.906f / max(0.35f, sin(0.7854f + MoonNorth())));
}

// How much of the night is the stars' alone: without a bright moon a faint light comes from overhead, or nothing would be seen at all
float StarsShare(float hour, float sun_high) {
    return (1.0f - min(1.0f, 2.0f * MoonPower(hour) * WSmooth(0.0f, 0.25f, MoonAt(hour).y))) * WSmooth(0.05f, 0.25f, -sun_high);
}

// The night's light on the land, and where it comes from
vec3 NightLight(float hour, float sun_high) {
    return MoonLight(hour, sun_high) + vec3(0.34f, 0.40f, 0.50f) * (0.013f * max(0.9f, WLuma(weather_base_sun_col)) * StarsShare(hour, sun_high));
}

vec3 NightFrom(float hour, float sun_high) {
    vec3 moon = MoonAt(hour);
    moon.y = max(moon.y, 0.05f);
    return normalize(mix(normalize(moon), vec3(0.25f, 0.95f, 0.18f), StarsShare(hour, sun_high)));
}

void MoonTell(const vec3 &in sun, const vec3 &in moon) {
    level.SendMessage("oo_sun " + sun.x + " " + sun.y + " " + sun.z + " " + moon.x + " " + moon.y + " " + moon.z);
}

// A session's own (sessions.as): any; a fight by night has one to see by
void MoonDraw(bool fight, float hour) {
    for(int tries = 0; tries < 40; ++tries) {
        moon_age = RangedRandomFloat(0.0f, 1.0f);

        if(!fight || (MoonPower(hour) > 0.4f && MoonAt(hour).y > 0.3f)) {
            return;
        }
    }

    moon_age = 0.5f;
}
