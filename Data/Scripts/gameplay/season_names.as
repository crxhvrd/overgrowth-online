// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: what the Weather screen (cheats_menu.as) and what runs the year (seasons.as) both know. A time of year is a number:
// 0 the first of March, 1 of June, 2 of September, 3 of December, 4 March again.

const array<string> kSeasonNames = {"Spring", "Summer", "Autumn", "Winter"};
const array<float> kSeasonTimes = {0.6f, 1.4f, 2.6f, 3.5f};  // (what choosing one sets: each at its fullest)

// What a kind of weather is in that season: snow falls in winter, rain in the rest of the year
int WeatherInSeason(int kind, bool winter) {
    if(kind == kWeatherRain || kind == kWeatherSnow) return winter ? kWeatherSnow : kWeatherRain;
    if(kind == kWeatherStorm || kind == kWeatherBlizzard) return winter ? kWeatherBlizzard : kWeatherStorm;
    return kind;
}

// How far north the sun stands, radians: 23.4 degrees at midsummer
float SunNorth(float year) {
    return 0.4084f * cos((year - 1.23f) * 1.5707963f);
}

// The hour the sun rises; it sets as long before midnight (45 degrees from the equator: WeatherArc)
float SunriseAt(float year) {
    float n = SunNorth(year);
    return 6.0f - asin(sin(n) / cos(n)) * 12.0f / 3.14159265f;
}
