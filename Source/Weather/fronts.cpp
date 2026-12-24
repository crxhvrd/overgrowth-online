// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
#include "fronts.h"

#include <algorithm>
#include <cmath>

namespace {

float Smooth(float from, float to, float x) {
    x = std::max(0.0f, std::min(1.0f, (x - from) / (to - from)));
    return x * x * (3.0f - 2.0f * x);
}

float Mix(float a, float b, float k) { return a + (b - a) * k; }

// (LiveSky::Update's: tall clouds boil up faster)
float Growth(const Fronts::Sky& s) { return 0.8f + 2.2f * s.kind; }

// Metres gone after `t` of `whole` minutes while the speed goes evenly from `a` to `b` metres a second
double Gone(float a, float b, double t, double whole) {
    return 60.0 * (a * t + (whole > 0.0 ? (b - a) * t * t / (2.0 * whole) : 0.0));
}

}  // namespace

namespace Fronts {

float Line(float change) {
    const float s = std::max(0.0f, std::min(1.0f, change)) * 2.0f - 1.0f;
    return 75000.0f * (0.10f * s + 0.90f * s * s * s);
}

float Here(float line) { return Smooth(0.0f, 1.0f, line / kWide + 0.5f); }

float Forecast::Pick(float from, float to) {
    uint32_t h = seed_ ^ (++picks_ * 2654435769u);
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return from + (to - from) * ((h >> 8) * (1.0f / 16777216.0f));
}

void Forecast::Begin(uint32_t seed, const Sky& own, int season, double since) {
    seed_ = seed ^ ((uint32_t)std::llround(since * 100.0) * 0x9E3779B1u);
    season_ = std::max(0, std::min(3, season));
    since_ = since;
    picks_ = 0;
    own_ = own;
    spells_.clear();
    Add(kFair, own, 0.0f, false, Pick(1.5f, 5.0f), 0.0f, 1.0f);
}

void Forecast::Add(Name name, const Sky& sky, float comes, bool sweeps, float stays, float rain, float sun) {
    Placed p;
    p.spell = {name, sky, comes, sweeps, stays, rain, sun};
    p.starts = p.blown = p.grown = 0.0;
    if (!spells_.empty()) {
        const Placed& last = spells_.back();
        const Sky& before = spells_.size() > 1 ? spells_[spells_.size() - 2].spell.sky : last.spell.sky;
        const Spell& l = last.spell;
        p.starts = last.starts + l.comes + l.stays;
        p.blown = last.blown + Gone(before.wind, l.sky.wind, l.comes, l.comes) + 60.0 * l.sky.wind * l.stays;
        p.grown = last.grown + Gone(Growth(before), Growth(l.sky), l.comes, l.comes) + 60.0 * Growth(l.sky) * l.stays;
    }
    spells_.push_back(p);
}

Sky Forecast::Fair() {
    // (summer's heaps small and high; more of a cover on either side of it, low in winter)
    static const float kCover[4] = {0.04f, 0.0f, 0.10f, 0.12f}, kBase[4] = {-100.0f, 0.0f, -200.0f, -300.0f};
    const float cover = Pick(0.18f, 0.52f), kind = Pick(0.40f, 0.58f), base = Pick(1050.0f, 1500.0f), streaks = Pick(0.0f, 0.6f), wind = Pick(6.0f, 11.0f);
    return {cover + kCover[season_], kind, base + kBase[season_], 0.0f, streaks, wind};
}

// What comes after the last spell so far, a fair one: a quiet change, a warm front or a storm. Every number is picked in a line
// of its own: the order of arguments is the compiler's
void Forecast::More() {
    // (spring: showers, soon over; summer: fair, or a storm; autumn: fronts one after the other, long rain; winter: closed skies, hardly a storm)
    static const float kQuiet[4] = {0.18f, 0.32f, 0.10f, 0.22f}, kFront[4] = {0.70f, 0.52f, 0.86f, 0.94f};
    static const float kRains[4] = {0.60f, 0.85f, 1.35f, 1.20f}, kCloses[4] = {0.7f, 1.0f, 1.5f, 1.8f}, kFairs[4] = {0.75f, 1.2f, 0.7f, 0.9f};
    const float which = Pick(0.0f, 1.0f);
    const Sky before = spells_.back().spell.sky;
    if (which >= kQuiet[season_] && which < kFront[season_]) {
        // High ice first, then the sky closes, lower and lower, until it rains
        Sky ice = before;
        ice.cover *= 0.6f;
        ice.streaks = 1.0f;
        const float ice_stays = Pick(1.5f, 3.0f), closed_stays = Pick(1.0f, 3.0f) * kCloses[season_], rain_stays = Pick(3.0f, 6.0f) * kRains[season_];
        const float rain = Pick(0.35f, 1.0f), wind = Pick(9.0f, 14.0f);
        Add(kHighIce, ice, 2.5f, false, ice_stays, 0.0f, 0.9f);
        Add(kOvercast, {0.96f, 0.20f, 950.0f, 0.35f, 0.0f, wind}, 4.0f, true, closed_stays, 0.0f, 0.20f);
        Add(kRain, {1.0f, 0.15f, 620.0f, 0.60f + 0.25f * rain, 0.0f, wind + 2.0f}, 2.0f, false, rain_stays, rain, 0.12f);
        const float broken_cover = Pick(0.50f, 0.66f), broken_stays = Pick(2.0f, 4.0f);
        Add(kBroken, {broken_cover, 0.40f, 1050.0f, 0.10f, 0.2f, wind}, 3.5f, true, broken_stays, 0.0f, 1.0f);
    } else if (which >= kFront[season_]) {
        // Heaps grow into towers, a storm comes with the cold air, and behind it the sky is swept clean
        const float towers = Pick(0.36f, 0.46f), towers_stay = Pick(2.0f, 4.0f), storm_stays = Pick(2.5f, 5.0f);
        const float rain = Pick(0.7f, 1.0f), clear_cover = Pick(0.12f, 0.30f), clear_stays = Pick(2.0f, 4.0f);
        Add(kTowers, {towers, 0.76f, 1100.0f, 0.15f, 0.4f, before.wind + 1.0f}, 3.0f, false, towers_stay, 0.0f, 1.0f);
        Add(kStorm, {0.88f, 0.97f, 750.0f, 0.85f, 0.0f, 19.0f}, 3.5f, true, storm_stays, rain, 0.12f);
        Add(kClearing, {clear_cover, 0.46f, 1450.0f, 0.0f, 0.25f, 12.0f}, 3.5f, true, clear_stays, 0.0f, 1.0f);
    }
    const Sky fair = Fair();
    const float stays = Pick(3.5f, 8.0f) * kFairs[season_];
    Add(kFair, fair, 3.0f, false, stays, 0.0f, 1.0f);
}

Now Forecast::At(double minutes) {
    minutes = std::max(0.0, std::min(minutes - since_, 100000.0));
    size_t i = 0;
    // (always one more than is under way: what comes next)
    while (spells_.back().starts <= minutes) {
        More();
    }
    i = spells_.size() - 1;
    while (i > 0 && spells_[i].starts > minutes) {
        --i;
    }
    const Placed& p = spells_[i];
    const Spell &to = p.spell, &from = spells_[i > 0 ? i - 1 : 0].spell, &next = spells_[i + 1].spell;
    const double gone = minutes - p.starts, coming = std::min(gone, (double)to.comes);

    Now n;
    n.from = from.sky;
    n.to = to.sky;
    n.change = to.comes > 0.0f ? (float)(coming / to.comes) : 1.0f;
    n.sweeps = to.sweeps;
    n.line = Line(n.change);
    n.here = to.sweeps ? Here(n.line) : Smooth(0.0f, 1.0f, n.change);
    // (it rains under the new clouds only, and stops with the last of the old)
    n.rain = std::max(from.rain * (1.0f - Smooth(0.0f, 0.5f, n.here)), to.rain * Smooth(0.6f, 1.0f, n.here));
    n.storm = n.here > 0.5f ? to.name == kStorm : from.name == kStorm;
    n.storm_from = from.name == kStorm;
    n.storm_to = to.name == kStorm;
    n.sun = Mix(from.sun, to.sun, n.here);
    // (what is felt on the ground is less than at the clouds, but for the gusts a front pushes along)
    n.wind = 0.3f * Mix(from.sky.wind, to.sky.wind, n.here) + (to.sweeps ? 14.0f * n.here * (1.0f - n.here) : 0.0f);
    n.blown = p.blown + Gone(from.sky.wind, to.sky.wind, coming, to.comes) + 60.0 * to.sky.wind * (gone - coming);
    n.grown = p.grown + Gone(Growth(from.sky), Growth(to.sky), coming, to.comes) + 60.0 * Growth(to.sky) * (gone - coming);
    const bool there = n.here > 0.5f;
    n.name = there ? to.name : from.name;
    n.next = there ? next.name : to.name;
    n.next_in = (float)(there ? spells_[i + 1].starts + next.comes * 0.5 - minutes : p.starts + to.comes * 0.5 - minutes);
    n.next_in = std::max(0.0f, n.next_in);
    return n;
}

}  // namespace Fronts
