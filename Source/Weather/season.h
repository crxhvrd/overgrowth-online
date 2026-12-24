// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: the time of year on the generated maps, and all that follows from it: new leaves and blossom, dry grass, leaves that
// turn and fall, dead turf. gameplay/seasons.as says when it is (Weather::Fall's last word); here it only ever goes forward, a season in half a
// minute, so that what one chooses comes about before one's eyes. The maps are made in the colours of June: the seasons are drawn over
// them (envobject.vert and .frag: season_now, winter_leaf, grass_stands).
#pragma once

#include <Math/vec3.h>
#include <Math/vec4.h>

#include <string>

namespace Weather {

struct Season {
    float year = 1.4f;     // 0 the first of March, 1 June, 2 September, 3 December .. 4
    float fresh = 0.0f;    // spring's new green, 0 .. 1 like all of these
    float dry = 0.0f;      // summer: a hint of yellow, more and more towards its end
    float turned = 0.0f;   // the leaves' colours in autumn
    float bare = 0.0f;     // how much of them has come down
    float dead = 0.0f;     // grass and turf in winter
    float flowers = 1.0f;
    float seeds = 1.0f;    // the grass's own
    float fallen = 0.6f;   // leaves on the ground; up to 2
    float pollen = 0.0f;   // what drifts in the sun
    float fireflies = 0.0f;
    float insects = 0.0f;  // flies and butterflies
};
const Season& Year();

void ClearYear();
void TellYear(float year);
// Once a frame. `at_once`: a level begins
void TurnYear(float seconds, bool at_once);

// What grows only for a part of the year (detailobjectsurface.h)
enum Grows { kAlways, kFlowers, kSeedHeads, kFerns, kReeds };  // (reeds: dry in winter, but as high as a man: they stand out of the snow)
Grows GrowsAs(const std::string& file);
float Stands(Grows what);
bool Leafy(const std::string& file);  // a plant with leaves among what grows as thick as grass: coloured as those that stand alone (envobject.frag)

// The leaves about a place: how late in autumn they turn, 0 .. 1, and into what. As wide as a crown, so that every tree has its own time
// and its own colour, one side a little ahead of the other (envobject.frag has the same)
float Late(float x, float z);
vec3 Autumn(float x, float z);
// For the shaders (ClusterInfo's season_now): new green, dry, turned (not yet dead)
vec4 SeasonNow();

}  // namespace Weather
