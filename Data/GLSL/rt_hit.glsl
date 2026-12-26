//-----------------------------------------------------------------------------
//           Name: rt_hit.glsl
//      Developer: Overgrowth Online (crxhvrd)
//    Description: What a traced reflection shows (rt_reflect.glsl's RtReflect): the thing its
//                 ray met, coloured and lit as envobject.frag draws that kind of thing, not
//                 by its colour texture alone. Rocks and the ground in their layers, with the
//                 turf, moss and tussocks laid on them; leaves with their season, lit through;
//                 grass in its ground's colour; rain and snow; the normals it is shaded by and
//                 its normal map; how rough and metallic it is. What draws it: the branch of
//                 envobject.frag each part names. Change one, change the other.
//                 Its light: the sun with a shadow ray of its own (thinned by grass), the
//                 light round it from the traced GI where the place is on screen too, else the
//                 level's ambient light by whether a ray from there gets out, the lamps.
//        License: Apache-2.0, like the rest of the engine (see LICENSE)
//-----------------------------------------------------------------------------
#if defined(RT_REFLECTIONS) && !defined(RT_RAYS_ONLY) && !defined(RT_HIT_GLSL)
#define RT_HIT_GLSL
#if defined(NATURAL)
    #include "plant_green.glsl"
    #include "rock_scan.glsl"
#endif

layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer RtNormals {
    uint packed_normal[];  // (10 bits an axis: vk_rt.cpp's MakeBlas)
};

// (vk_rt.h's Surface::Kind)
const uint kRtThing = 0u, kRtLeaves = 1u, kRtGrass = 2u, kRtLand = 3u, kRtLayered = 4u, kRtBody = 5u, kRtMade = 6u;

struct RtFace {
    vec3 corner[3];  // in the world
    vec3 n;          // toward the ray
    vec2 uv[3];
    vec2 at;         // the hit's own uv
    float uv_share;  // how much of the texture lies on a square metre
    float width;     // how wide the look is there
};

vec4 RtTexel(uint slot, vec2 uv, float scale, RtFace f) {
    vec2 size = vec2(textureSize(rt_textures[nonuniformEXT(slot)], 0));
    float lod = 0.5 * log2(max(f.uv_share * scale * scale * size.x * size.y, 1e-12)) + log2(max(f.width, 1e-5));
    return textureLod(rt_textures[nonuniformEXT(slot)], uv, max(0.0, lod));
}

vec3 RtAverage(uint slot) {
    return max(textureLod(rt_textures[nonuniformEXT(slot)], vec2(0.5), 20.0).xyz, vec3(0.01));
}

// The normal its corners have there, in the world (none known: the face's)
vec3 RtSmooth(RtMaterial m, uint primitive, vec2 bary, mat3 to_object, vec3 face_n) {
    uint kind = m.kind & 15u;
    if (kind == kRtBody) {
        return face_n;  // (skinned: its buffer holds the pose it was made in)
    }
    uint borrow, carry;
    uint low = usubBorrow(m.indices.x, 16u, borrow);
    RtIndices where = RtIndices(uvec2(low, m.indices.y - borrow));
    uint on = where.index[1];
    if (on == 0u || where.index[2] != 0x4E524D4Cu) {
        return face_n;
    }
    low = uaddCarry(m.indices.x, on, carry);
    RtNormals normals = RtNormals(uvec2(low, m.indices.y + carry));
    RtIndices indices = RtIndices(m.indices);
    vec3 share = vec3(1.0 - bary.x - bary.y, bary), n = vec3(0.0);
    for (int i = 0; i < 3; ++i) {
        uint bits = normals.packed_normal[indices.index[primitive * 3u + uint(i)]];
        n += (vec3(bits & 1023u, (bits >> 10u) & 1023u, (bits >> 20u) & 1023u) / 511.0 - 1.0) * share[i];
    }
    if (kind == kRtLeaves) {
        // (one the wind moves is in the world already, its turn beside it: AddPlant)
        vec3 q = m.surface.xyz, t = cross(q, n);
        n += 2.0 * (t * m.surface.w + cross(q, t));
    }
    n = n * to_object;
    float len = length(n);
    return len > 1e-6 ? n / len : face_n;
}

#if defined(NATURAL)
// A rock's scan there, by its mean (rock_scan.glsl's LookAtRock): the side that shows most of it
vec3 RtRock(uint scan, vec3 at, vec3 n, float turns, RtFace f) {
    vec3 sides = abs(n);
    vec2 uv = RockAt(at * turns, sides.y >= max(sides.x, sides.z) ? 1 : sides.x >= sides.z ? 0 : 2);
    RtFace flat_face = f;
    flat_face.uv_share = turns * turns;
    vec3 usual = RtAverage(scan);
    return RtTexel(scan, uv, 1.0, flat_face).xyz / usual * mix(vec3(1.0), RtTexel(scan, uv * kRockBroad + 0.37, kRockBroad, flat_face).xyz / usual, 0.70);
}
#endif

// What it is made of there, as its draw has it
struct RtStuff {
    vec3 color;
    vec3 through;  // (leaves: the light that comes through them)
    float white;   // (the snow on it)
    vec3 n;
    float rough, metal, reflects;
};

RtStuff RtMadeOf(RtMaterial m, RtFace f, vec3 at, vec3 n, mat3 to_object, vec3 object_at, float away) {
    uint kind = m.kind & 15u, normal_kind = (m.kind >> 4u) & 3u;
    RtStuff s;
    s.color = vec3(0.35);
    s.through = vec3(0.0);
    s.white = 0.0;
    s.n = n;
    s.rough = 0.8;
    s.metal = 0.0;
    s.reflects = 0.04;
    if (kind != kRtLeaves && kind != kRtGrass) {
        s.rough = m.surface.x;
        s.metal = m.surface.y;
        s.reflects = m.surface.z;
    }
    if (m.texture == kRtNoTexture) {
        return s;
    }
    vec4 own = RtTexel(m.texture, f.at, 1.0, f);
    s.color = own.xyz;
    vec4 bumps = m.normal_map == kRtNoTexture ? vec4(0.5, 0.5, 1.0, 1.0) : RtTexel(m.normal_map, f.at, 1.0, f);
    if (m.normal_map != kRtNoTexture) {
        if (normal_kind == 1u) {
            s.n = normalize(UnpackObjNormal(bumps) * to_object);
        } else if (normal_kind == 2u) {
            vec3 e1 = f.corner[1] - f.corner[0], e2 = f.corner[2] - f.corner[0];
            vec2 d1 = f.uv[1] - f.uv[0], d2 = f.uv[2] - f.uv[0];
            float turn = d1.x * d2.y - d2.x * d1.y;
            if (abs(turn) > 1e-12) {
                vec3 t = normalize((e1 * d2.y - e2 * d1.y) / turn), b = -normalize((e2 * d1.x - e1 * d2.x) / turn), bump = UnpackTanNormal(bumps);
                s.n = normalize(t * bump.x + b * bump.y + n * max(bump.z, 0.2));
            }
        } else if (normal_kind == 3u) {
            s.n = normalize(bumps.xyz * 2.0 - 1.0);
        }
        if (!(dot(s.n, n) > 0.0)) {
            s.n = n;
        }
    }
    if ((kind == kRtMade || kind == kRtThing) && m.weights != kRtNoTexture) {  // (its material map: tex24)
        vec3 p = RtTexel(m.weights, f.at, 1.0, f).xyz;
        s.rough = p.y;
        s.metal = p.z;
    }

    if (kind == kRtLand || kind == kRtLayered) {
        // (#DETAILMAP4)
        vec3 base = own.xyz;
        vec4 w = m.weights == kRtNoTexture ? vec4(0.0) : RtTexel(m.weights, f.at, 1.0, f);
        w.w = max(0.0, 1.0 - (w.x + w.y + w.z));
        w /= max(w.x + w.y + w.z + w.w, 0.001);
        vec3 all = vec3(0.0), average = vec3(0.0);
        float sum = 0.0;
        #if defined(NATURAL)
            bool scanned = (m.flags & kRtRock) != 0u;
        #else
            const bool scanned = false;
        #endif
        for (int i = 0; i < 4 && !scanned; ++i) {
            if (w[i] <= 0.004 || m.layer[i] == kRtNoTexture) {
                continue;
            }
            vec3 usual = RtAverage(m.layer[i]);
            average += usual * w[i];
            float share = w[i];
            vec3 c;
            if (kind == kRtLand) {
                RtFace flat_face = f;
                flat_face.uv_share = 0.01;  // (a tenth of a turn a metre: envobject.vert's detail_tex_coord)
                vec2 uv = at.xz * 0.1;
                c = RtTexel(m.layer[i], uv, 1.0, flat_face).xyz;
                #if defined(NATURAL)
                    float height = clamp(dot(c, vec3(0.3, 0.6, 0.1)) / dot(usual, vec3(0.3, 0.6, 0.1)), 0.2, 2.2);
                    share *= mix(1.0, height * height, clamp(4.0 * w[i] * (1.0 - w[i]), 0.0, 1.0));
                    c *= mix(vec3(1.0), clamp(RtTexel(m.layer[i], uv.yx * 0.137 + 0.31, 0.137, flat_face).xyz / usual, vec3(0.45), vec3(1.7)), 0.45);
                #endif
            } else {
                c = RtTexel(m.layer[i], f.at * m.more[i], m.more[i], f).xyz;
            }
            all += c * share;
            sum += share;
        }
        s.color = sum > 0.0 ? mix(all / sum * (base / max(average, vec3(0.01))), base, min(1.0, away / 200.0)) : base;  // (CALC_DETAIL_FADE)
        #if defined(NATURAL)
            if (kind == kRtLand) {
                s.color *= mix(vec3(1.0), vec3(0.70, 0.62, 0.60), w[0] * (1.0 - smoothstep(16.0, 46.0, away)));
                float tussock = 0.40 * noise(at.xz * 0.16) + 0.65 * noise(at.xz * 0.6) * (1.0 - smoothstep(0.5, 1.5, f.width)) +
                                0.80 * noise(at.xz * 1.9) * (1.0 - smoothstep(0.16, 0.5, f.width));
                tussock *= smoothstep(12.0, 42.0, away) * (w[0] + 0.5 * w[2]);
                s.color *= max(vec3(0.3), 1.0 + vec3(0.52, 0.46, 0.38) * tussock);
                #if defined(PBR)
                    // (its grass by the season)
                    float living = clamp((s.color.g / max(s.color.r, 0.001) - 0.95) * 6.0, 0.0, 1.0), drift = 0.6 * noise(at.xz * 0.21) + 0.4 * noise(at.xz * 1.3 + 17.0);
                    s.color *= mix(vec3(1.0), vec3(1.03, 1.07, 0.86), season_now.x * living);
                    s.color = mix(s.color, dot(s.color, vec3(0.3, 0.6, 0.1)) * vec3(1.40, 1.10, 0.52), living * clamp(season_now.y * (0.72 + 0.7 * drift), 0.0, 0.85));
                    s.color = mix(s.color, dot(s.color, vec3(0.3, 0.6, 0.1)) * vec3(1.22, 1.04, 0.50), living * season_now.z * clamp(0.40 + 0.5 * drift, 0.0, 0.8));
                    s.color = mix(s.color, dot(s.color, vec3(0.3, 0.6, 0.1)) * vec3(1.28, 1.02, 0.66), 0.88 * living * snow_now.w);
                    // (where no tuft is drawn any more it is turf: far_meadow.glsl, its mean)
                    s.color = mix(s.color, GrassTone(base, base, 0.5, drift, 0.0), w[0] * smoothstep(20.0, 62.0, away));
                #endif
            } else {
                if (scanned) {
                    s.color = base * RtRock(m.layer[0], at, s.n, kRockFace, f);
                }
                s.color *= mix(vec3(1.0), m.tint, bumps.a);
                float broad = noise(at.xz * 0.045 + at.y * 0.03), fine = noise(at.xz * 0.9 + at.y * 0.7), along = at.x * 0.8 - at.z * 0.6;
                float streak = noise(vec2(along * 0.55, at.y * 0.035)) * 0.6 + noise(vec2(along * 1.7, at.y * 0.09)) * 0.4;
                float steep = 1.0 - clamp(s.n.y, 0.0, 1.0);
                s.color = RockTone(s.color);
                s.color *= vec3(0.90, 0.87, 0.82) * (1.0 + 0.22 * broad);
                s.color *= 1.0 - 0.42 * smoothstep(0.10, 0.75, streak) * smoothstep(0.35, 0.8, steep);
                float grain = clamp(dot(s.color, vec3(0.3, 0.6, 0.1)) / 0.13, 0.4, 1.8);
                float shade = smoothstep(0.15, -0.55, dot(normalize(s.n.xz + vec2(0.0001)), normalize(ws_light.xz)));
                float moss = shade * smoothstep(-0.15, 0.55, broad + 0.6 * fine) * 0.55;
                vec3 moss_color = vec3(0.034, 0.046, 0.012), turf_color = vec3(0.047, 0.066, 0.013);
                #if defined(PBR)
                    moss_color = mix(moss_color, vec3(0.040, 0.040, 0.020), snow_now.w);
                    turf_color = mix(turf_color * mix(vec3(1.0), vec3(1.03, 1.07, 0.86), season_now.x), vec3(0.076, 0.066, 0.022), 0.55 * season_now.y + 0.35 * season_now.z);
                    turf_color = mix(turf_color, vec3(0.082, 0.064, 0.036), snow_now.w);
                #endif
                float turf = smoothstep(0.60, 0.80, s.n.y + 0.14 * fine + 0.06 * broad);
                s.color = mix(mix(s.color, moss_color * grain, moss), turf_color * mix(1.0, grain, 0.5), turf);
                s.rough = mix(s.rough, 0.92, max(moss, turf));
            }
        #else
            if (kind == kRtLayered) {
                s.color *= mix(vec3(1.0), m.tint, bumps.a);
            }
        #endif
    } else if (kind == kRtLeaves) {
        // (#PLANT)
        s.through = m.weights == kRtNoTexture ? s.color : RtTexel(m.weights, f.at, 1.0, f).xyz;
        s.rough = 0.68;
        vec4 turned = vec4(0.0);
        float fresh = 0.0, old = 0.0;
        #if defined(PBR)
            if (dot(m.more, vec4(1.0)) > 0.0) {
                if (m.more.x > 1.5) {
                    turned = vec4(1.12, 0.97, 0.84, 1.0);
                } else {
                    float leafy = smoothstep(0.08, 0.30, (max(s.color.r, s.color.g) - s.color.b) / max(max(s.color.r, s.color.g), 0.02));
                    float late = 1.0 - smoothstep(0.15, 0.85, WindNoise(at.xz * 0.13)), hue = smoothstep(0.15, 0.85, WindNoise(at.xz * 0.06 + 37.0));
                    float gone = clamp(1.5 * m.more.x - 0.5 * late, 0.0, 1.0), turns = smoothstep(0.0, 1.0, m.more.y * 2.0 - 0.75 * late - 0.125);
                    vec3 into = hue < 0.6 ? mix(vec3(1.55, 1.12, 0.22), vec3(1.75, 0.80, 0.20), smoothstep(0.35, 0.6, hue)) : mix(vec3(1.75, 0.80, 0.20), vec3(1.80, 0.50, 0.24), smoothstep(0.72, 0.9, hue));
                    into = mix(into, vec3(1.18, 0.70, 0.33), max(0.8 * smoothstep(0.45, 0.95, gone), 0.08));
                    turned = vec4(into, 0.92 * min(1.0, 3.0 * leafy) * turns);
                    fresh = leafy * m.more.z;
                    old = leafy * (1.0 - turns);
                }
            }
        #endif
        #if defined(NATURAL)
            s.through = max(s.through, s.color * 0.42);
            s.color = LeafGreen(s.color * vec3(0.56, 0.66, 0.38));
            s.through = LeafThrough(s.through * vec3(0.62, 0.78, 0.30));
            float bough = 0.65 * noise(at.xz * 0.45 + at.y * 0.37) + 0.35 * noise(at.xz * 1.9 - at.y * 1.3);
            vec3 turn = vec3(1.0 + 0.30 * bough, 1.0 + 0.22 * bough, 1.0 + 0.06 * bough) * LeafTint(m.tint);
        #else
            vec3 turn = m.tint;
        #endif
        s.color *= turn;
        #if defined(NATURAL)
            s.through *= turn * min(vec3(1.0), 1.15 / max(LeafTint(m.tint), vec3(0.01)));
        #else
            s.through *= turn;
        #endif
        s.color = mix(s.color, dot(s.color, vec3(0.3, 0.6, 0.1)) * turned.rgb, turned.a);
        s.through = m.more.x > 1.5 ? vec3(0.0) : mix(s.through, dot(s.through, vec3(0.3, 0.6, 0.1)) * turned.rgb, turned.a);
        #if defined(PBR)
            s.color *= mix(vec3(1.0), vec3(1.12, 1.10, 0.80), fresh) * mix(vec3(1.0), vec3(1.16, 0.95, 0.72), season_now.y * old);
            s.through *= mix(vec3(1.0), vec3(1.22, 1.16, 0.86), fresh);
        #endif
    } else if (kind == kRtGrass) {
        // (#DETAIL_OBJECT: more its card's average colour and how much of the ground's it takes; surface its height, how much brighter)
        vec3 ground = m.more.xyz;
        if (m.weights != kRtNoTexture) {
            vec2 land = at.xz * m.emission + 0.5;
            ground = textureLod(rt_textures[nonuniformEXT(m.weights)], vec2(land.x, 1.0 - land.y), 0.0).rgb;
        }
        ground *= m.tint;
        s.color = mix(s.color, ground * s.color / max(m.more.xyz, vec3(0.01)), m.more.w) * (1.0 + m.surface.y);
        s.rough = 0.68;
        s.reflects = 0.032;
        #if defined(NATURAL)
        if (m.surface.z > 0.5) {  // (a plant, not gravel)
            float living = clamp((s.color.g / max(s.color.r, 0.001) - 1.0) * 7.0, 0.0, 1.0);
            float leafy = m.surface.z > 1.5 ? 1.0 : 0.0;  // (a fern, not grass)
            s.color = leafy > 0.5 ? LeafGreen(s.color * vec3(0.52, 0.61, 0.35)) : GrassGreen(s.color * mix(vec3(0.70, 0.72, 0.66), vec3(0.80, 0.76, 0.40), living));
            float up = clamp(object_at.y / max(m.surface.x, 0.0001), 0.0, 1.0), drift = 0.6 * noise(at.xz * 0.21) + 0.4 * noise(at.xz * 1.3 + 17.0);
            s.color *= (1.0 + 0.30 * drift) * mix(0.60, 1.05, smoothstep(0.0, 0.55, up));
            s.color = mix(ground * 0.62, s.color, smoothstep(-0.05, 0.38, up));
            s.color = mix(s.color, dot(s.color, vec3(0.3, 0.6, 0.1)) * vec3(1.34, 1.17, 0.50), (1.0 - leafy) * living * smoothstep(0.35, 1.0, up) * clamp(0.28 + 0.65 * drift, 0.0, 0.62));
            #if defined(PBR)
                s.color *= mix(vec3(1.0), vec3(1.04, 1.10, 0.84), season_now.x * living * smoothstep(0.05, 0.6, up));
                s.color = mix(s.color, dot(s.color, vec3(0.3, 0.6, 0.1)) * vec3(1.46, 1.13, 0.50), (1.0 - 0.6 * leafy) * living * clamp(season_now.y * (0.60 + 0.7 * drift + 0.35 * up), 0.0, 0.90));
                s.color = mix(s.color, dot(s.color, vec3(0.3, 0.6, 0.1)) * vec3(1.24, 1.04, 0.48), living * season_now.z * clamp(0.40 + 0.5 * drift, 0.0, 0.8));
                s.color = mix(s.color, dot(s.color, vec3(0.3, 0.6, 0.1)) * vec3(1.42, 1.13, 0.72), 0.92 * snow_now.w);
            #endif
        }
        #endif
    } else {
        // (tinted as its draw tints it: by its normal map's alpha)
        s.color *= mix(vec3(1.0), m.tint, m.tint_mask == kRtNoTexture ? 1.0 : RtTexel(m.tint_mask, f.at, 1.0, f).a);
        #if defined(NATURAL) && defined(PBR)
        if ((m.flags & kRtRock) != 0u) {
            s.color = RockTone(mix(own.xyz, RtAverage(m.texture), 0.65)) * RtRock(m.layer[0], at, s.n, kRockStone, f) * mix(vec3(1.0), m.tint, bumps.a);
        }
        if (kind == kRtThing && (m.flags & kRtAlphaTested) == 0u) {
            float lum = dot(s.color, vec3(0.3, 0.6, 0.1));
            s.color.b = min(s.color.b, s.color.g * 1.02);
            float patches = 0.6 * noise(at.xz * 1.6 + at.y * 1.1) + 0.4 * noise(at.xz * 5.3 - at.y * 4.1);
            float moss = smoothstep(0.25, 0.95, 0.75 * s.n.y - 0.30 * dot(s.n.xz, normalize(ws_light.xz + vec2(0.0001))) + 0.75 * patches) * 0.62;
            float green = smoothstep(0.12, 0.45, (s.color.g - max(s.color.r, s.color.b)) / max(s.color.g, 0.001));
            s.color *= mix(vec3(1.0), vec3(0.88, 0.68, 0.72), green);
            s.color = mix(s.color, vec3(0.040, 0.054, 0.014) * clamp(lum / 0.12, 0.45, 1.7), moss * (1.0 - green));
        }
        #endif
    }

    #if defined(PBR)
        // Rain, then snow
        float wet = weather_ground.x;
        if (kind == kRtLeaves || kind == kRtGrass) {
            s.color *= 1.0 - 0.17 * wet;
            s.rough = mix(s.rough, 0.46, wet);
        } else {
            s.color *= 1.0 - 0.30 * wet * (1.0 - s.metal);
            s.rough = mix(s.rough, min(s.rough, 0.35), 0.7 * wet);
        }
        if (snow_now.y > 0.0 && kind != kRtBody) {
            float white = kind == kRtLeaves ? snow_now.y * smoothstep(0.05, 1.05, s.n.y + 0.75 * SnowPatches(at * 2.6)) * 0.80
                        : kind == kRtGrass  ? snow_now.y * clamp(0.60 + 0.35 * SnowPatches(at * 1.7), 0.0, 0.95)
                                            : SnowLies(at, s.n.y, SnowPatches(at));
            white *= SnowOpen(at);
            s.color = mix(s.color, SnowColor(at, 0.0), white);
            s.through *= 1.0 - 0.8 * white;
            s.rough = mix(s.rough, 0.80, white);
            s.reflects = mix(s.reflects, 0.022, white);
            s.metal *= 1.0 - white;
            s.white = kind == kRtLeaves || kind == kRtGrass ? 0.0 : white;
        }
    #endif
    return s;
}

bool RtStopped(vec3 origin, vec3 dir, float t_min, float t_max, uint mask) {
    rayQueryEXT q;
    rayQueryInitializeEXT(q, rt_scene, gl_RayFlagsTerminateOnFirstHitEXT, mask, origin, t_min, dir, t_max);
    while (rayQueryProceedEXT(q)) {
        if (rayQueryGetIntersectionTypeEXT(q, false) == gl_RayQueryCandidateIntersectionTriangleEXT && RtAlphaSolid(q)) {
            rayQueryConfirmIntersectionEXT(q);
        }
    }
    return rayQueryGetIntersectionTypeEXT(q, true) != gl_RayQueryCommittedIntersectionNoneEXT;
}

// The place where the picture has this point too (the depth prepass saw it): the light found and denoised for it there. How sure that is, 0 .. 1
float RtOnScreen(vec3 at, out ivec2 px) {
    px = ivec2(0);
    #if defined(RT_LIGHTING)
        vec4 p = projection_view_mat * vec4(at, 1.0);
        if (p.w <= 0.0) {
            return 0.0;
        }
        vec3 seen = p.xyz / p.w;
        vec2 uv = seen.xy * 0.5 + 0.5, rim = min(uv, 1.0 - uv), size = vec2(textureSize(tex21, 0));
        if (min(rim.x, rim.y) <= 0.0) {
            return 0.0;
        }
        px = ivec2(uv * size);
        float depth = texelFetch(tex21, px, 0).g;
        if (depth <= 0.0 || abs(depth - seen.z) > 0.012 * seen.z) {
            return 0.0;
        }
        return smoothstep(0.0, 0.06, min(rim.x, rim.y));
    #else
        return 0.0;
    #endif
}

vec3 RtReflect(vec3 pos, vec3 normal, vec3 dir, float roughness, vec3 miss) {
    uint seed = RtHash(uint(gl_FragCoord.x) + uint(gl_FragCoord.y) * 65536u) ^ RtHash(uint(time * 977.0));
    if (roughness > 0.0) {
        // (a direction in a cone round the reflection, as wide as the roughness: a sample
        // a pixel, a frame; the temporal pass averages them)
        float u1 = float(RtHash(seed)) * (1.0 / 4294967296.0);
        float u2 = float(RtHash(seed + 1u)) * (1.0 / 4294967296.0);
        vec3 t = normalize(abs(dir.y) < 0.99 ? cross(dir, vec3(0.0, 1.0, 0.0)) : cross(dir, vec3(1.0, 0.0, 0.0)));
        vec3 b = cross(dir, t);
        float r = roughness * roughness * sqrt(u1);
        float a = 6.28318531 * u2;
        vec3 spread = normalize(dir + (t * cos(a) + b * sin(a)) * r);
        dir = dot(spread, normal) > 0.0 ? spread : dir;  // (not into the surface)
    }
    float dist = length(pos - cam_pos);
    vec3 origin = pos + normal * (0.01 + dist * 0.002);
    rayQueryEXT q;
    rayQueryInitializeEXT(q, rt_scene, gl_RayFlagsNoneEXT, 0xDFu, origin, 0.0, dir, 10000.0);
    while (rayQueryProceedEXT(q)) {
        if (rayQueryGetIntersectionTypeEXT(q, false) == gl_RayQueryCandidateIntersectionTriangleEXT && RtAlphaSolid(q)) {
            rayQueryConfirmIntersectionEXT(q);
        }
    }
    if (rayQueryGetIntersectionTypeEXT(q, true) == gl_RayQueryCommittedIntersectionNoneEXT) {
        return miss;
    }
    float hit_t = rayQueryGetIntersectionTEXT(q, true);
    vec3 hit = origin + dir * hit_t;
    RtMaterial m = rt_materials[rayQueryGetIntersectionInstanceCustomIndexEXT(q, true)];
    uint primitive = uint(rayQueryGetIntersectionPrimitiveIndexEXT(q, true)), kind = m.kind & 15u;
    vec2 bary = rayQueryGetIntersectionBarycentricsEXT(q, true);
    // The hit's face, in world space (its triangle as the BLAS holds it, placed by its instance)
    vec3 v[3];
    rayQueryGetIntersectionTriangleVertexPositionsEXT(q, true, v);
    mat4x3 to_world = rayQueryGetIntersectionObjectToWorldEXT(q, true);
    mat4x3 to_object = rayQueryGetIntersectionWorldToObjectEXT(q, true);
    RtFace f;
    for (int i = 0; i < 3; ++i) {
        f.corner[i] = to_world * vec4(v[i], 1.0);
    }
    vec3 n = cross(f.corner[1] - f.corner[0], f.corner[2] - f.corner[0]);
    float n_len = length(n);
    n = n_len > 1e-12 ? n / n_len : -dir;
    bool turned = dot(n, dir) > 0.0;
    f.n = turned ? -n : n;  // (the side the ray came from)
    f.uv[0] = RtHitUv(m, primitive, vec2(0.0));
    f.uv[1] = RtHitUv(m, primitive, vec2(1.0, 0.0));
    f.uv[2] = RtHitUv(m, primitive, vec2(0.0, 1.0));
    f.at = f.uv[0] * (1.0 - bary.x - bary.y) + f.uv[1] * bary.x + f.uv[2] * bary.y;
    vec2 d1 = f.uv[1] - f.uv[0], d2 = f.uv[2] - f.uv[0];
    f.uv_share = abs(d1.x * d2.y - d2.x * d1.y) / max(n_len, 1e-9);
    #if defined(RT_LIGHTING)
        float pixel = 1.2 / float(textureSize(tex21, 0).y);
    #else
        float pixel = 0.001;
    #endif
    f.width = ((dist + hit_t) * pixel + hit_t * roughness * roughness * 0.5) / sqrt(max(0.15, abs(dot(n, dir))));
    n = f.n;

    if ((m.flags & kRtEmitter) != 0u) {
        // (lava and the like: their own light, as bright as their draw)
        vec3 glow = m.texture == kRtNoTexture ? vec3(0.35) : RtTexel(m.texture, f.at, 1.0, f).xyz;
        glow *= mix(vec3(1.0), m.tint, m.tint_mask == kRtNoTexture ? 1.0 : RtTexel(m.tint_mask, f.at, 1.0, f).a);
        return mix(glow * m.emission, GetAmbientColor(hit, -dir) * GetFogColorMult(), GetHazeAmount(dir * hit_t, haze_mult));
    }
    bool waterfall = (m.flags & kRtWaterfall) != 0u, leaves = kind == kRtLeaves, grass = kind == kRtGrass;
    vec3 smooth_n = waterfall ? vec3(0.0, 1.0, 0.0) : RtSmooth(m, primitive, bary, mat3(to_object), n);
    if (!leaves && !waterfall && dot(smooth_n, n) < 0.0) {
        smooth_n = turned ? -smooth_n : n;
    }
    RtStuff s;
    if (waterfall) {  // (its draw is its light alone: its texture is only its alpha)
        s.color = vec3(1.0);
        s.through = vec3(0.0);
        s.n = smooth_n;
        s.rough = 1.0;
        s.metal = s.reflects = s.white = 0.0;
    } else {
        s = RtMadeOf(m, f, hit, smooth_n, mat3(to_object), to_object * vec4(hit, 1.0), length(hit - cam_pos));
    }

    vec3 l = normalize(ws_light);
    ivec2 px;
    float seen = RtOnScreen(hit, px);
    float lambert = waterfall ? max(0.0, 0.5 * l.y) : max(0.0, dot(s.n, l));
    float sun = 0.0;
    if ((lambert > 0.0 || leaves || grass) && primary_light_color.a > 0.0) {
        float known = -1.0;
        #if defined(RT_LIGHTING)
            if (seen >= 1.0) {
                known = texelFetch(tex21, px, 0).r;
            }
        #endif
        if (known < 0.0) {
            // (a leaf isn't its neighbours' shadow at once: rt_shadow.comp's kOwnLeaves)
            vec3 from = hit + n * (dot(n, l) >= 0.0 ? 1.0 : -1.0) * (0.01 + hit_t * 0.001);
            known = RtStopped(from, l, leaves ? 0.25 : 0.0, 10000.0, 0x2Fu) ? 0.0 : 1.0;  // (0x2F: the crowns as GI meets them, not every leaf: a pond in a wood took 3 ms more)
            float near_by = 1.0 - smoothstep(15.0, 24.0, length(hit - cam_pos));
            if (known > 0.0 && near_by > 0.0 && !leaves && rt_lean < 1.0 && RtStopped(from, l, grass ? 0.1 : 0.0, 1.5, 0x90u)) {
                known = mix(1.0, grass ? 0.58 : 0.42, near_by);
            }
        }
        sun = known * CloudShadow(hit);
    }

    // The light round it
    float ambient_dim, env_dim, open = 1.0;
    RtDecalDimming(hit, ambient_dim, env_dim);
    vec3 up_n = grass ? vec3(0.0, 1.0, 0.0) : s.n, back_way = reflect(dir, s.n);
    vec3 ambient = GetAmbientColor(hit, up_n) * ambient_dim * env_dim, around = leaves || grass ? ambient : GetAmbientColor(hit, back_way) * ambient_dim * env_dim;
    #if defined(RT_LIGHTING) && defined(RT_GI)
        if (seen < 1.0) {
            // (the traced GI's place isn't known: does a ray from here get out? What stops one gives back a part of the light)
            float r = sqrt(float(RtHash(seed + 2u)) * (1.0 / 4294967296.0)), a = 6.28318531 * float(RtHash(seed + 3u)) * (1.0 / 4294967296.0);
            vec3 t = normalize(abs(up_n.y) < 0.99 ? cross(up_n, vec3(0.0, 1.0, 0.0)) : cross(up_n, vec3(1.0, 0.0, 0.0)));
            vec3 way = normalize(t * (r * cos(a)) + cross(up_n, t) * (r * sin(a)) + up_n * sqrt(max(0.0, 1.0 - r * r)));
            open = rt_lean >= 1.0 ? 0.60 : RtStopped(hit + n * (0.02 + hit_t * 0.001), way, leaves ? 0.25 : 0.0, 40.0, 0x2Fu) ? 0.30 : 1.0;
            ambient *= open;
            around *= open;
        }
        if (seen > 0.0) {
            float lit = mod(texelFetch(tex21, px, 0).b, 256.0) * (1.0 / 255.0);
            vec4 sh0 = texelFetch(tex22, px, 0);
            vec3 sh1 = texelFetch(tex23, px, 0).xyz;
            ambient = mix(ambient, RtGiResolve(sh0, sh1, up_n) * lit, seen);
            around = mix(around, leaves || grass ? ambient : RtGiResolve(sh0, sh1, back_way) * lit, seen);
        }
    #endif
    ambient *= GetAmbientContrib(1.0);
    around *= GetAmbientContrib(1.0);
    vec3 sky_down = vec3(0.0);
    #if defined(NATURAL)
        ambient *= NATURAL_SHADE;
        sky_down = textureLod(spec_cubemap, vec3(0.0, 1.0, 0.0), 5.0).xyz * (NATURAL_SKYLIGHT * open);
    #endif
    vec3 sun_in = GetDirectColor(sun) * primary_light_color.a;
    vec3 light = sun_in * (lambert + SunSpread(dot(s.n, l), kSnowSpread) * s.white) + ambient + sky_down + RtPointLights(hit, s.n, n, ambient_dim, waterfall);
    if (waterfall) {
        return mix(light, GetAmbientColor(hit, -dir) * GetFogColorMult(), GetHazeAmount(dir * hit_t, haze_mult));
    }
    #if defined(NATURAL)
        if (grass) {
            // (a thin blade: lit from both sides alike, the sun shining through it)
            light = mix(light, light * 0.45 + sun_in * 0.30, 0.75);
            light += sun_in * vec3(0.48, 0.52, 0.13) * (0.10 + 1.3 * pow(max(0.0, dot(dir, l)), 4.0));
        }
    #endif

    // What it shines, and the rest in its colour
    vec3 back = vec3(0.0), shine = vec3(0.0);
    #if defined(PBR)
    {
        float rough = clamp(s.rough, 0.045, 1.0), a2 = pow(rough, 4.0);
        vec3 f0 = mix(vec3(s.reflects), s.color, s.metal), view = -dir, bump = dot(s.n, view) > 0.0 ? s.n : n;
        float edge = clamp(50.0 * f0.g, 0.0, 1.0) * max(1.0 - rough, f0.g);
        edge = leaves || grass ? min(edge, 0.08) : kind == kRtLand ? max(f0.g, edge * edge) : edge;
        float nv = clamp(dot(bump, view), 0.0001, 1.0), nl = clamp(dot(bump, l), 0.0, 1.0);
        vec4 r = rough * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
        float k = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;
        vec2 ab = vec2(-1.04, 1.04) * k + r.zw;
        back = clamp(f0 * ab.x + ab.y * edge, vec3(0.0), vec3(1.0));
        if (nl > 0.0) {
            vec3 h = normalize(view + l);
            float nh = clamp(dot(bump, h), 0.0, 1.0), d = nh * nh * (a2 - 1.0) + 1.0, vh = 1.0 - clamp(dot(view, h), 0.0, 1.0);
            float spread = a2 / (d * d), masks = 0.5 / max(nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2), 0.00001);
            shine = sun_in * (f0 + max(vec3(edge) - f0, vec3(0.0)) * pow(vh, 5.0)) * (spread * masks * nl) * (leaves || grass ? 0.38 : 1.0);
            #if defined(NATURAL)
                shine *= grass ? 1.0 : 0.42;
            #endif
        }
    }
    #endif
    vec3 color = light * s.color * (1.0 - s.metal) * (1.0 - back) + shine + around * back;
    if (leaves) {
        #if defined(NATURAL)
            s.through *= LeafLets(dot(s.n, l) * (dot(s.n, dir) > 0.0 ? -1.0 : 1.0), dot(dir, l));
        #endif
        color += (sun_in + ambient) * GammaCorrectFloat(0.6) * s.through * (1.0 - back);
    }

    // The air between the mirror and it (that before the mirror is put on the mirror)
    #if defined(NATURAL)
        vec3 air = textureLod(spec_cubemap, normalize(vec3(dir.x, max(dir.y, 0.0) + 0.12, dir.z)), 3.0).xyz * vec3(0.62, 0.73, 0.88);
        float night = NaturalNight(spec_cubemap);
        vec3 left = exp(-vec3(0.00024, 0.00032, 0.00048) * (hit_t * hit_t / (hit_t + 500.0)));
        color = color * left + NightAir(air, 0.0, night) * (1.0 - left);
        if (weather_fog.x > 0.0) {
            float clear = exp(-fog_thick(weather_fog, weather_wind.zw, pos, dir, hit_t));
            vec3 above = textureLod(spec_cubemap, vec3(0.0, 1.0, 0.0), 5.0).xyz * 0.7 + 0.3 * textureLod(spec_cubemap, normalize(vec3(dir.x, 0.25, dir.z)), 4.0).xyz;
            color = color * clear + fog_light(NightAir(above, 0.0, night), weather_bow.rgb * weather_fog.w, dot(dir, l), weather_flash.w) * (1.0 - clear);
        }
        return color;
    #else
        return mix(color, GetAmbientColor(hit, -dir) * GetFogColorMult(), GetHazeAmount(dir * hit_t, haze_mult));
    #endif
}

#endif
