// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: a character's fur (Source/Graphics/fur.h), in envobject.vert and .frag, #FUR_SHELL. The body is drawn as many layers,
// one draw of as many instances. First their depth: each keeps what the hairs cut out of it. Then their colour, once a pixel, where a layer
// is what the depth has. A hair is told by the place on the skin it grows from, as the model stands: the same in every layer, so it goes
// up through them however they are blown about, and it stays the same hair as the body moves.
#ifndef FUR_GLSL
#define FUR_GLSL

const float kFurLongest = 0.050;  // metres (fur.cpp)

// What the fur of this kind is like (Data/Fur/coats.txt)
uniform vec4 fur_hair;  // how wide a hair is, metres; how dense they stand, 1: as a rabbit's; how wide a tuft is, metres; how much it draws together
uniform vec4 fur_kind;  // how flat it lies, 0: as a rabbit's; its gloss, 1: a rabbit's; how much of it is short underfur; how uneven its lengths, 1: a rabbit's

#if defined(FUR_VERTEX)

uniform vec4 fur_shells;  // how many layers, and the frame's part of a step; 1 / how many; the time; how much of its length it has (far off: less)
uniform int fur_base;     // each bone's swing, in the bones' buffer
in vec4 fur_up_attrib;    // off the skin; how long it gets about here, metres
in vec4 fur_lie_attrib;   // which way it lies
out vec4 fur_root;        // where it grows; how far up this layer is, metres
out vec3 fur_along;       // which way the hair goes here, in the world
out float fur_wet;

// How far this layer is from the skin at this vertex. `body`: its bones; `swung`: their swing, and how strong the wind is
vec3 FurOut(mat3 body, vec3 rest, vec4 swung, float wet) {
    float layer = fur_shells.x - 0.5 - float(gl_InstanceID);  // (the outermost first: what is under it needs no look then)
    float up = layer * fur_shells.y, high = fur_up_attrib.w * fur_shells.w * mix(1.0, 0.8, wet);
    vec3 n = body * fur_up_attrib.xyz, t = body * fur_lie_attrib.xyz;
    float size = length(n);
    n /= max(size, 0.0001);
    t = normalize(t - n * dot(t, n) + vec3(0.00001));
    // it leaves the skin at a slant and lies down towards its end; pushed, all but its foot gives way
    vec3 push = swung.xyz;
    float ripple = sin(fur_shells.z * 9.0 + dot(rest, vec3(31.0, 23.0, 27.0))) + 0.6 * sin(fur_shells.z * 14.3 + dot(rest, vec3(-47.0, 39.0, 53.0)));
    push += normalize(push + vec3(0.0001)) * (ripple * 0.16 * min(swung.w, 2.0));
    vec3 goes = n * (mix(0.80, 0.55, up) * (1.0 - 0.45 * fur_kind.x)) + t * (mix(0.35, 0.85, up) * (1.0 + 0.5 * fur_kind.x)) + push * (0.25 + 0.75 * up) * (1.0 - 0.6 * wet) - n * (0.25 * wet);
    goes = normalize(goes + n * max(0.0, 0.30 - dot(goes, n)));
    fur_along = normalize(goes + (t * 0.4 + push * 0.4) * up);
    fur_root = vec4(rest, high * up);
    return goes * (high * up * size);
}

#else

in vec4 fur_root;
in vec3 fur_along;
in float fur_wet;

uint FurHash(ivec3 c) {
    uint h = uint(c.x) * 0x8DA6B343u ^ uint(c.y) * 0xD8163841u ^ uint(c.z) * 0xCB1AB31Fu;
    h ^= h >> 13u;
    h *= 0x5BD1E995u;
    return h ^ (h >> 15u);
}

vec3 FurSpot(uint h) {
    return vec3(h & 1023u, (h >> 10u) & 1023u, (h >> 20u) & 1023u) * (1.0 / 1023.0);
}

// The nearest one's middle, of those strewn a cell apart: how far from it, and which it is
float FurNearest(vec3 p, out vec3 middle, out uint id) {
    vec3 c = floor(p - 0.5);
    float best = 9.0;
    for (int i = 0; i < 8; ++i) {
        vec3 at = c + vec3(i & 1, (i >> 1) & 1, i >> 2);
        uint h = FurHash(ivec3(at));
        vec3 spot = at + 0.5 + (FurSpot(h) - 0.5) * 0.8, off = p - spot;
        float d = dot(off, off);
        if (d < best) {
            best = d;
            middle = spot;
            id = h;
        }
    }
    return sqrt(best);
}

// Some are other than the rest: where there is underfur, the few long ones; where they stand thin, those that are missing
float FurOdd(uint id) {
    return fract(dot(FurSpot(id), vec3(7.3, 5.1, 3.7)));
}

// Is there a hair here? `up`: how far along itself, 0 .. 1; `id`: which it is. `longest`: how long the fur is here, metres; `pixel`: a
// pixel's width on the skin, metres
bool FurHair(float longest, float pixel, float wet, out float up, out uint id) {
    up = 0.0;
    id = 0u;
    if (longest < 0.0012) {
        return false;
    }
    float along = fur_root.w / longest;
    if (along >= 1.0) {
        return false;
    }
    // Tufts: the ends of the hairs lean together, more so wet
    float tuft_wide = fur_hair.z;
    vec3 root = fur_root.xyz, tuft;
    uint tuft_id;
    FurNearest(root / tuft_wide, tuft, tuft_id);
    float drawn = min(0.80, fur_hair.w + 0.45 * wet) * along;
    root = tuft * tuft_wide + (root - tuft * tuft_wide) / (1.0 - drawn * along);
    vec3 other;
    uint other_id;
    FurNearest(root / tuft_wide, other, other_id);
    if (other_id != tuft_id) {
        return false;  // (between two of them, where they have drawn apart)
    }
    float tall = 1.0 - min(0.30 * fur_kind.w, 0.6) * (1.0 - FurSpot(tuft_id).x);
    // Hairs, as fine as can be seen: several are one further off
    float wide = fur_hair.x * exp2(ceil(max(0.0, log2(pixel / fur_hair.x) + 0.1)));
    vec3 middle;
    float off = FurNearest(root / wide, middle, id);
    float own = tall * (1.0 - min(0.38 * fur_kind.w, 0.7) * (1.0 - FurSpot(id).y)), odd = FurOdd(id);
    own *= mix(1.0, odd < 0.42 ? 1.0 : 0.52, fur_kind.z);
    if (odd > fur_hair.y) {
        own *= 0.25;
    }
    up = along / own;
    // its foot covers the skin, its end is a point
    return up < 1.0 && off < mix(1.05, 0.12, pow(up, 0.75 * max(1.0, fur_hair.y)));
}

// How far one hair can be told from the next, 1 .. 0: smaller than a pixel they are one tone, not a speckle
float FurTold(float pixel) {
    return 1.0 - 0.85 * smoothstep(0.0008, 0.0035, pixel * (0.0011 / fur_hair.x));
}

// The same where they point at the eye: only their ends are seen, as dots with the dark between them
float FurSide(vec3 looks, vec3 hair) {
    return 1.0 - 0.75 * smoothstep(0.70, 0.95, abs(dot(looks, hair)));
}

// How much light gets down to there
float FurOpen(float up, float told) {
    return mix(0.82, mix(0.48, 1.0, smoothstep(0.0, 0.8, up)), told);
}

vec3 FurColor(vec3 color, float up, uint id, float told) {
    vec3 own = mix(vec3(0.5), FurSpot(id), told);
    up = mix(0.62, up, told);
    color *= 0.87 + 0.26 * own.x;
    color = mix(color, color * vec3(1.06, 0.99, 0.84), own.z * 0.6);
    color *= 1.0 + fur_kind.z * told * (FurOdd(id) < 0.42 ? -0.14 * up : 0.10);  // (underfur is paler than what stands over it)
    return color * mix(0.72, 1.02, smoothstep(0.0, 1.0, up));
}

// The light along hairs: a glint off their skin, a coloured one from inside a little further on, and the sun through their ends
vec3 FurShine(vec3 hair, vec3 n, vec3 view, vec3 light, vec3 sun, vec3 color, float up, uint id, float sleek, float told) {
    vec3 own = mix(vec3(0.5), FurSpot(id), told), h = normalize(view + light);
    sleek = min(1.0, sleek * fur_kind.y);
    vec3 t1 = normalize(hair + n * (0.10 + 0.16 * (own.y - 0.5))), t2 = normalize(hair - n * (0.18 + 0.20 * (own.x - 0.5)));
    float a = dot(t1, h), b = dot(t2, h);
    float facing = smoothstep(-0.25, 0.35, dot(n, light));
    float glint = pow(max(0.0, 1.0 - a * a), mix(26.0, 80.0, sleek)) * mix(0.006, 0.040, sleek);
    vec3 inner = color * (pow(max(0.0, 1.0 - b * b), 9.0) * 0.13);
    float through = pow(max(0.0, -dot(view, light)), 5.0) * (1.0 - max(0.0, dot(n, view)));
    // (in the fur's own colour for the most part: white, it bleached brown fur wherever the sun ran along it)
    vec3 tone = color / max(max(color.r, max(color.g, color.b)), 0.02);
    vec3 lit = (mix(vec3(1.0), tone, 0.75) * glint + inner) * facing + mix(color, sqrt(max(color, vec3(0.0))), 0.5) * (through * 0.55);
    return sun * lit * mix(0.6, smoothstep(0.05, 0.9, up), told);
}

#endif
#endif
