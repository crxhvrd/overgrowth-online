//-----------------------------------------------------------------------------
//           Name: rt_reflect.glsl
//      Developer: Overgrowth Online (crxhvrd)
//    Description: Reflections ray traced in the colour pass (envobject.frag #RT_REFLECTIONS:
//                 Vulkan, the scene's TLAS from VkRt::SceneForDraws). A ray along the
//                 reflection (a little spread by the roughness) meets the scene: its
//                 triangle read back from the BLAS (position fetch), coloured and lit as the
//                 colour pass draws that kind of thing (rt_hit.glsl), a glowing surface (lava)
//                 by its own colour. No picture read from the screen, only the light traced
//                 for a place that is on it.
//                 Nothing met: the captured reflection (the caller's).
//                 Alpha-tested meshes stop rays where their alpha is 0.5 or more.
//                 The shader preprocessor makes a program that includes this GLSL 460 with
//                 the ray query extensions when RT_REFLECTIONS is defined (Shaders)
//        License: Apache-2.0, like the rest of the engine (see LICENSE)
//-----------------------------------------------------------------------------
#if defined(RT_REFLECTIONS)

// (the engine binds these: vk_compile's AssignBindings, vk_draw)
uniform accelerationStructureEXT rt_scene;
struct RtMaterial {
    uvec2 indices;  // (device addresses)
    uvec2 uvs;      // (0: none)
    uint texture;   // a slot in rt_textures (0xFFFFFFFF: none)
    float scroll;   // how far its texture moves down a second (#SCROLL_*)
    uint flags;     // 1 alpha-tested, 2 emitter, 4 waterfall
    uint tint_mask; // a slot whose alpha masks the tint (0xFFFFFFFF: all of it)
    vec3 tint;      // its colour tint (the editor's: instance_color_tint)
    float emission; // an emitter's light, by its colour (as its draw); grass: 1 / how wide the land is
    // (rt_hit.glsl's)
    uint kind;      // what draws it (Surface::Kind), << 4 how its normal map is meant: 1 its model's space, 2 its surface's, 3 the world's
    uint normal_map;
    uint weights;   // how much of each layer; leaves: what light comes through; grass: the land's colour; else roughness and metal
    uint pad;
    vec4 surface;   // roughness, metalness, reflectance; leaves: the turn the wind's copy has in it; grass: height, how much brighter, 1 a plant
    uint layer[4];  // (kRtRock: the first its scan's colour)
    vec4 more;      // layers: their sizes; leaves: their season; grass: its average colour, how much of the ground's it takes
};
layout(std430) readonly buffer RtMaterials {
    RtMaterial rt_materials[];
};
uniform sampler2D rt_textures[];
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer RtIndices {
    uint index[];
};
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer RtUvs {
    vec2 uv[];
};

vec3 GetFogColorMult();  // (envobject.frag's, further on)
// (envobject.frag's too: the ambient light at a place as the colour pass lights it: the
// level's light volumes, its light probes, else the sky's cube map)
vec3 GetAmbientColor(vec3 world_vert, vec3 ws_normal);

const uint kRtNoTexture = 0xFFFFFFFFu;
const uint kRtAlphaTested = 1u, kRtEmitter = 2u, kRtWaterfall = 4u, kRtRock = 128u;

// A hit's uv (as envobject.vert hands its draw the uvs: scrolled, flipped)
vec2 RtHitUv(RtMaterial m, uint primitive, vec2 bary) {
    if (m.uvs == uvec2(0u)) {
        return vec2(0.0);
    }
    RtIndices indices = RtIndices(m.indices);
    RtUvs uvs = RtUvs(m.uvs);
    uint tri = primitive * 3u;
    vec2 uv = uvs.uv[indices.index[tri]] * (1.0 - bary.x - bary.y) + uvs.uv[indices.index[tri + 1u]] * bary.x +
              uvs.uv[indices.index[tri + 2u]] * bary.y;
    uv.y = 1.0 - (uv.y - time * m.scroll);
    return uv;
}

uint RtHash(uint v);

// A candidate on an alpha-tested mesh: solid where its texture is (alpha 0.5 or more, as
// its draw's discard); a waterfall, drawn see-through, as much as its alpha (a different
// cut a pixel and a frame: the temporal pass blends them as its draw blends it)
bool RtAlphaSolid(rayQueryEXT q) {
    RtMaterial m = rt_materials[rayQueryGetIntersectionInstanceCustomIndexEXT(q, false)];
    if (m.texture == kRtNoTexture) {
        return true;
    }
    uint primitive = uint(rayQueryGetIntersectionPrimitiveIndexEXT(q, false));
    vec2 uv = RtHitUv(m, primitive, rayQueryGetIntersectionBarycentricsEXT(q, false));
    float cut = 0.5;
    if ((m.flags & kRtWaterfall) != 0u) {
        uint seed = RtHash(uint(gl_FragCoord.x) * 7919u + uint(gl_FragCoord.y) * 104729u + uint(time * 977.0) + primitive * 31u);
        cut = (float(seed & 0xFFFFu) + 0.5) * (1.0 / 65536.0);
    }
    return textureLod(rt_textures[nonuniformEXT(m.texture)], uv, 0.0).a >= cut;
}

// Something between `origin` and t_max along `dir` (the sun's shadow at a hit)
bool RtBlocked(vec3 origin, vec3 dir, float t_max) {
    rayQueryEXT q;
    rayQueryInitializeEXT(q, rt_scene, gl_RayFlagsTerminateOnFirstHitEXT, 0x4Fu, origin, 0.0, dir, t_max);  // (not grass: a whole field put out a reflection's sun)
    while (rayQueryProceedEXT(q)) {
        if (rayQueryGetIntersectionTypeEXT(q, false) == gl_RayQueryCandidateIntersectionTriangleEXT && RtAlphaSolid(q)) {
            rayQueryConfirmIntersectionEXT(q);
        }
    }
    return rayQueryGetIntersectionTypeEXT(q, true) != gl_RayQueryCommittedIntersectionNoneEXT;
}

// (PCG, Jarzynski and Olano: the spread's directions)
uint RtHash(uint v) {
    uint state = v * 747796405u + 2891336453u;
    uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

#if !defined(RT_RAYS_ONLY)  // (weather_fog.frag wants no more than the rays)
// 1: so little of a reflection is seen (water looked down into gives back a fiftieth) that what it meets is lit without rays for the grass'
// shadow, the open sky about it and the lamps. A hit had up to four rays of its own
float rt_lean = 0.0;

// The light a reflection brings back from `pos` (the surface) along `dir`, spread by
// `roughness` (0: a mirror); nothing met: `miss`
vec3 RtReflect(vec3 pos, vec3 normal, vec3 dir, float roughness, vec3 miss);
float RtReflectWeight(float roughness);

// A reflection as the colour pass would look it up (`captured`, the reflection captures),
// traced where the surface is smooth enough, blended into the captured one as it roughens
vec3 RtReflection(vec3 pos, vec3 normal, vec3 dir, float roughness, vec3 captured) {
    float traced = RtReflectWeight(roughness);
    if (traced <= 0.0) {
        return captured;
    }
    return mix(captured, RtReflect(pos, normal, dir, roughness, captured), traced);
}

// The colour pass's ambient dimming at a place (CalculateDecals's: the shadow decals there
// as ambient_mult, the environment shadow decals as env_ambient_mult: what keeps a cave
// dark), from every decal in view (a hit can be off the screen: no cluster of its own)
void RtDecalDimming(vec3 p, out float ambient_dim, out float env_dim) {
    ambient_dim = 1.0;
    env_dim = 1.0;
    #if !defined(NO_DECALS)
        for (uint i = 0u; i < num_decals; ++i) {
            DecalData decal = FetchDecal(i);
            int type = int(decal.tint[3]);
            if (type != decalShadow && type != decalEnvShadow && type != decalEnvShadowSquare) {
                continue;
            }
            vec3 temp = (transpose(mat_from_quat(decal.rotation)) * (p - decal.position)) / decal.scale;
            if (abs(temp.x) < 0.5 && abs(temp.y) < 0.5 && abs(temp.z) < 0.5) {
                if (type == decalShadow) {
                    ambient_dim *= max(0.5, min(1.0, length(temp * 2.0)));
                } else if (type == decalEnvShadow) {
                    env_dim *= mix((max(0.5, min(1.0, length(temp * 2.0))) - 0.5) * 2.0, 1.0, decal.tint[0]);
                } else {
                    env_dim *= mix((clamp(sdRoundBox(temp * 4.0, vec3(0.875), 0.125), 0.5, 1.0) - 0.5) * 2.0, 1.0, decal.tint[0]);
                }
            }
        }
    #endif
}

// The point lights' light at a place (CalculateLightContrib's falloff and facing), from
// every light in view, dimmed as the colour pass dims them there
// (CalculateLightContrib's: a waterfall's facing a constant half, as its draw has it)
vec3 RtLightColor(PointLightData l, vec3 p, vec3 n, bool waterfall) {
    vec3 to_light = l.pos - p;
    float len = length(to_light);
    float dist = max(0.8, len);
    float falloff = min(1.0, max(0.0, (1.0 / dist / dist) * (1.0 - dist / l.radius)));
    if (falloff <= 0.0) {
        return vec3(0.0);
    }
    float bias = max(0.0, (0.8 - len) / 0.8 * 2.0);
    float d = waterfall ? 0.5 : max(0.0, dot(to_light / max(len, 1e-6), n) + bias) / (1.0 + bias);
    return falloff * d * l.color;
}

// (their shadows too, as rt_shadow.comp's light rays: one light picked by its share of the
// light and its ray traced, stopped by the faces turned toward it, not by glowing surfaces;
// what it gives over its chance of being picked. Without it a fire's light went through
// the rock into reflections)
vec3 RtPointLights(vec3 p, vec3 n, vec3 face, float dim, bool waterfall) {
    // (one walk over the lights: a weighted reservoir keeps one, each light in turn taking
    // its place by its share of the light so far: the same pick as by the whole sum, without
    // a second walk that fetches and weighs every light again)
    uint seed = RtHash(uint(gl_FragCoord.x) * 31u + uint(gl_FragCoord.y) * 7177u) ^ RtHash(uint(time * 977.0) + 5u);
    float total = 0.0, picked_share = 0.0;
    vec3 picked_color = vec3(0.0), picked_pos = vec3(0.0);
    for (uint i = 0u; i < num_lights; ++i) {
        PointLightData l = FetchPointLight(i);
        vec3 c = RtLightColor(l, p, n, waterfall);
        float share = dot(c, vec3(0.2126, 0.7152, 0.0722));
        if (share <= 0.0) {
            continue;
        }
        total += share;
        seed = RtHash(seed);
        if (float(seed) * (1.0 / 4294967296.0) * total < share) {
            picked_share = share;
            picked_color = c;
            picked_pos = l.pos;
        }
    }
    if (total <= 0.0 || picked_share <= 0.0) {
        return vec3(0.0);
    }
    vec3 to_light = picked_pos - p;
    vec3 dir = to_light / max(length(to_light), 1e-6);
    vec3 origin = p + face * (dot(face, dir) >= 0.0 ? 0.02 : -0.02);
    float t_max = length(picked_pos - origin) - 0.25;  // (rt_light_clearance's default)
    bool blocked = false;
    if (t_max > 0.0 && rt_lean < 1.0) {
        rayQueryEXT q;
        rayQueryInitializeEXT(q, rt_scene, gl_RayFlagsTerminateOnFirstHitEXT | gl_RayFlagsCullFrontFacingTrianglesEXT, 0x43u, origin, 0.0, dir,
                              t_max);
        while (rayQueryProceedEXT(q)) {
            if (rayQueryGetIntersectionTypeEXT(q, false) == gl_RayQueryCandidateIntersectionTriangleEXT && RtAlphaSolid(q)) {
                rayQueryConfirmIntersectionEXT(q);
            }
        }
        blocked = rayQueryGetIntersectionTypeEXT(q, true) != gl_RayQueryCommittedIntersectionNoneEXT;
    }
    return blocked ? vec3(0.0) : picked_color * (total / picked_share) * dim;
}

// (RtReflect itself, what its ray meets coloured and lit as it is drawn: rt_hit.glsl, further on in envobject.frag)

// How much of a reflection is traced by its roughness (the game's 0..1, before its 0.9
// remap): all of it up to kRtTracedRoughness * 0.6, none past kRtTracedRoughness (the
// captured reflection there: a ray a pixel is too noisy for rough surfaces without a
// denoiser)
const float kRtTracedRoughness = 0.4;
float RtReflectWeight(float roughness) {
    return 1.0 - smoothstep(kRtTracedRoughness * 0.6, kRtTracedRoughness, roughness);
}

#endif
#endif  // RT_REFLECTIONS
