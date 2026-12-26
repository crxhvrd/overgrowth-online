// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: a far tree as one card (#CARD; Source/MapGen/card_baker.h, docs_impostor_plan.md). The card stands across the way to the
// eye; each pixel takes one of the four pictures painted from the sides nearest to that way, by noise, as often as it is near (the temporal pass
// averages them), and looks for the place its ray meets the tree by the depth in the picture

// (the same in card_baker.cpp)
const float kCardFrame = 128.0;
const vec2 kCardSize = vec2(2048.0, 1024.0);
const int kCardAround[7] = int[7](24, 24, 24, 20, 18, 12, 6);
const int kCardFirst[7] = int[7](0, 24, 48, 72, 92, 110, 122);
const float kCardUp[7] = float[7](0.0, 0.17453293, 0.36651914, 0.59341195, 0.87266463, 1.18682389, 1.50098316);

vec3 CardRight(vec3 way) {
    return abs(way.y) > 0.9998 ? vec3(1.0, 0.0, 0.0) : normalize(vec3(way.z, 0.0, -way.x));
}

vec3 CardTurn(vec4 q, vec3 v) {
    vec3 a = 2.0 * cross(q.xyz, v);
    return v + a * q.w + cross(q.xyz, a);
}

#if defined(CARD_LOOK)
    in vec3 card_spot;       // the place on the card, about its middle, in the tree's own directions and metres
    flat in vec3 card_way;   // the way to the eye, so too
    flat in vec4 card_mid;   // the middle in the world, the tree's scale
    flat in vec4 card_turned;
    uniform vec4 card_place;    // w: all of the tree is within this of the middle
    uniform vec4 card_through;  // the light its leaves let by to their own colour; w 1: a temporal pass averages the noise

    struct CardSeen {
        vec4 color;    // a: above a half it is there
        vec3 normal, world;
        float wood;
    };

    float CardNoise(vec2 at) {
        return fract(52.9829189 * fract(dot(at, vec2(0.06711056, 0.00583715))));
    }

    CardSeen CardLook(float frame) {
        CardSeen seen;
        vec2 at = gl_FragCoord.xy + 5.588238 * frame;
        vec3 by = card_through.w > 0.5 ? vec3(CardNoise(at), fract(sin(dot(at, vec2(12.9898, 78.233))) * 43758.547), fract(sin(dot(at, vec2(39.346, 11.135))) * 24634.635)) : vec3(0.5);
        float radius = card_place.w;
        float spread = max(length(dFdx(card_spot)), length(dFdy(card_spot)));  // (metres a pixel)
        float mip = clamp(log2(max(spread * kCardFrame / (2.0 * radius), 0.0001)) - 1.8, 0.0, 3.5);  // (as fine as the finished picture is)

        float up = asin(clamp(card_way.y, -1.0, 1.0));
        int ring = 0;
        while (ring < 5 && up > kCardUp[ring + 1]) ++ring;
        if (0.5 + 0.15 * (by.y - 0.5) < (up - kCardUp[ring]) / (kCardUp[ring + 1] - kCardUp[ring])) ++ring;
        int count = kCardAround[ring];
        float round = fract(atan(card_way.x, card_way.z) / 6.2831853) * float(count);
        int side = int(floor(round + 0.5 + 0.15 * (by.z - 0.5))) % count;

        float a = 6.2831853 * float(side) / float(count), b = kCardUp[ring];
        vec3 to = vec3(cos(b) * sin(a), sin(b), cos(b) * cos(a)), right = CardRight(to), high = cross(to, right);
        vec2 cell = vec2(float((kCardFirst[ring] + side) % 16), float((kCardFirst[ring] + side) / 16)) * kCardFrame;
        float steep = max(0.25, dot(card_way, to)), edge = 0.5 * exp2(ceil(mip));

        vec3 place = card_spot - card_way * (dot(card_spot, to) / steep);
        vec2 texel = vec2(0.5 + 0.5 * dot(place, right) / radius, 0.5 - 0.5 * dot(place, high) / radius) * kCardFrame;
        float deep = (textureLod(tex1, (cell + clamp(texel, edge, kCardFrame - edge)) / kCardSize, mip + 1.0).a * 2.0 - 1.0) * radius;
        place = card_spot + card_way * ((deep - dot(card_spot, to)) / steep);
        texel = vec2(0.5 + 0.5 * dot(place, right) / radius, 0.5 - 0.5 * dot(place, high) / radius) * kCardFrame;
        bool out_of_it = any(lessThan(texel, vec2(0.0))) || any(greaterThan(texel, vec2(kCardFrame)));
        vec2 uv = (cell + clamp(texel, edge, kCardFrame - edge)) / kCardSize;
        seen.color = textureLod(tex0, uv, mip);
        seen.wood = textureLod(tex1, uv, mip).g;
        deep = (textureLod(tex1, uv, mip + 1.0).a * 2.0 - 1.0) * radius;
        place = card_spot + card_way * ((deep - dot(card_spot, to)) / steep);

        // (how much of it is there: as many of its pixels)
        // (thin branches are lost in the smaller levels: a fifth a level)
        seen.color.a = out_of_it ? 0.0 : seen.color.a * (1.0 + 0.22 * mip) + 0.5 - mix(0.4, 0.6, by.x);
        #if defined(DEPTH_ONLY)
            seen.normal = vec3(0.0, 1.0, 0.0);
        #else
        vec2 flat_normal = textureLod(translucency_tex, uv, mip).ga * 2.0 - 1.0;
        vec3 n = vec3(flat_normal.x, 1.0 - abs(flat_normal.x) - abs(flat_normal.y), flat_normal.y);
        if (n.y < 0.0) n.xz = (1.0 - abs(n.zx)) * vec2(n.x < 0.0 ? -1.0 : 1.0, n.z < 0.0 ? -1.0 : 1.0);
        seen.normal = normalize(CardTurn(card_turned, normalize(n)));
        #endif
        seen.world = card_mid.xyz + CardTurn(card_turned, place) * card_mid.w;
        return seen;
    }
#endif
