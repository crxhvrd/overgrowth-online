// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: weather that changes by itself on the generated maps (docs_weather_plan.md, stage 3).
// A map's seed gives a row of spells: fair days, a warm front with high ice, a closed sky and rain, or towers that grow into a
// storm. All of it is worked out from the seed and the minutes gone by, so every PC online has the same weather with only the
// clock told. The sky is drawn by LiveSky (Graphics/clouds.h), rain and light by gameplay/fronts.as.
#pragma once

#include <cstdint>
#include <vector>

namespace Fronts {

struct Sky {
    float cover, kind, base, dark, streaks, wind;  // (LiveSky::Weather's)
};

enum Name { kFair, kHighIce, kOvercast, kRain, kBroken, kTowers, kStorm, kClearing };

struct Spell {
    Name name;
    Sky sky;
    float comes;   // minutes until it is there ...
    bool sweeps;   // ... over the horizon, with the wind; else all over the sky at once
    float stays;   // minutes from then on
    float rain;    // 0 .. 1
    float sun;     // what a closed sky leaves of it (single clouds have shadows of their own)
};

struct Now {
    Sky from, to;
    float change;      // from one to the other, 1: there
    bool sweeps;
    float line;        // metres along the wind from the map's middle: how far the front has come
    float here;        // how much of the change has come to the map's middle
    float rain, sun;   // here
    bool storm;
    bool storm_from, storm_to;  // which of the two skies is one
    float wind;        // on the ground, metres a second
    double blown;      // how far the wind has carried the clouds since the start, metres ...
    double grown;      // ... and how far they have grown out of themselves (clouds.glsl)
    Name name, next;
    float next_in;     // minutes until the next is here
};

const float kWide = 4500.0f;  // a front from its first new clouds to its last old ones, metres

// Where a front is, `change` of its time gone: fast far away, slower overhead
float Line(float change);
// How much of the change has come to the map's middle with the line there
float Here(float line);

class Forecast {
   public:
    // `own`: the map's own sky, how it all begins. `season`: 0 spring .. 3 winter, `since`: the minute it begins
    void Begin(uint32_t seed, const Sky& own, int season, double since);
    Now At(double minutes);

   private:
    void More();
    void Add(Name name, const Sky& sky, float comes, bool sweeps, float stays, float rain, float sun);
    float Pick(float from, float to);
    Sky Fair();

    struct Placed {
        Spell spell;
        double starts;         // minutes: when it begins to come
        double blown, grown;   // until then
    };
    std::vector<Placed> spells_;
    Sky own_ = {};
    uint32_t seed_ = 0, picks_ = 0;
    int season_ = 1;
    double since_ = 0.0;
};

}  // namespace Fronts
