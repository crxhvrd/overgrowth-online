// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Global illumination from a grid of light round the camera (config rt_gi_grid), in place of rt_gi.comp's ray for every pixel. vk_rt.cpp puts
// this file at the end of rt_gi.comp (GRID: its main() left out, its rays and its light at what they meet kept), vk_field.cpp at the end of
// gi_field.comp (FIELD: the same without ray tracing hardware):
//   GRID_TRACE    a group a point of the grid, some of them a frame: 64 rays all round, what they bring averaged over time into the point
//   GRID_RESOLVE  the picture's pixels, each from the eight points about it: written as the colour pass reads the denoised light (its SH)
// The points lie in four boxes, one in another, each three times as wide and as coarse as the last. A point keeps the light round it (a colour
// and which way it leans: spherical harmonics) and how far it sees each way (so that light doesn't come through walls)

const ivec3 kSide = ivec3(32, 16, 32);
const uint kPoints = 32u * 16u * 32u;
const int kBoxes = 4;
const uint kEvery[4] = uint[4](8u, 16u, 32u, 64u);  // (a box's points take turns: each once in so many frames)
const uint kFull = 1u << 8;                          // (GridPoint::state: in the ground or a wall, no light of its own)

struct GridPoint {
    uint key;    // whose place it holds (0: none yet)
    uint state;  // how many times traced (at most 255), kFull
    uint light[6];
};
#if defined(GRID_TRACE)
layout(set = 0, binding = 12, std430) buffer GridPoints {
    GridPoint grid[];
};
layout(set = 0, binding = 13, std430) buffer GridSight {
    uint sight[];  // 8 x 8 directions a point (octahedral): how far it sees and that squared, as shares of GridReach
};
#else
layout(set = 0, binding = 12, std430) readonly buffer GridPoints {
    GridPoint grid[];
};
layout(set = 0, binding = 13, std430) readonly buffer GridSight {
    uint sight[];
};
#endif

float GridStep(int box) {
    return float(pc.debug.y >> 8u) * 0.01 * float(int[4](1, 3, 9, 27)[box]);
}

float GridReach(float step) {
    return step * 2.6;  // (past a cell's far corner)
}

ivec3 GridCorner(int box) {
    return ivec3(floor(pc.camera.xyz / GridStep(box))) - kSide / 2 + 1;
}

uint GridIndex(int box, ivec3 cell) {
    uvec3 c = uvec3(cell & (kSide - 1));  // (it stays in place while the box moves with the camera)
    return uint(box) * kPoints + (c.z * uint(kSide.y) + c.y) * uint(kSide.x) + c.x;
}

uint GridKey(int box, ivec3 cell) {
    return Hash(uint(cell.x) ^ Hash(uint(cell.y) ^ Hash(uint(cell.z) * 4u + uint(box)))) | 1u;
}

vec2 Octahedral(vec3 d) {
    d /= abs(d.x) + abs(d.y) + abs(d.z);
    vec2 p = d.y >= 0.0 ? d.xz : (1.0 - abs(d.zx)) * vec2(d.x >= 0.0 ? 1.0 : -1.0, d.z >= 0.0 ? 1.0 : -1.0);
    return p * 0.5 + 0.5;
}

vec3 FromOctahedral(vec2 uv) {
    vec2 p = uv * 2.0 - 1.0;
    vec3 d = vec3(p.x, 1.0 - abs(p.x) - abs(p.y), p.y);
    float under = max(-d.y, 0.0);
    d.x += d.x >= 0.0 ? -under : under;
    d.z += d.z >= 0.0 ? -under : under;
    return normalize(d);
}

// Over the map's edge: the texel it goes on in on the sphere
uint SightTexel(uint point, ivec2 t) {
    if (t.x < 0 || t.x > 7) {
        t = ivec2(clamp(t.x, 0, 7), 7 - t.y);
    }
    if (t.y < 0 || t.y > 7) {
        t = ivec2(7 - t.x, clamp(t.y, 0, 7));
    }
    return point * 64u + uint(t.y * 8 + t.x);
}

vec2 Sight(uint point, vec3 dir) {
    vec2 at = Octahedral(dir) * 8.0 - 0.5;
    ivec2 t = ivec2(floor(at));
    vec2 f = at - vec2(t);
    vec2 a = mix(unpackHalf2x16(sight[SightTexel(point, t)]), unpackHalf2x16(sight[SightTexel(point, t + ivec2(1, 0))]), f.x);
    vec2 b = mix(unpackHalf2x16(sight[SightTexel(point, t + ivec2(0, 1))]), unpackHalf2x16(sight[SightTexel(point, t + ivec2(1, 1))]), f.x);
    return mix(a, b, f.y);
}

// The light about a place: a colour and how it leans along x, y, z (radiance toward d: c + x * d.x + y * d.y + z * d.z)
struct Around {
    vec3 c, x, y, z;
};

Around Unpack(uint i) {
    vec2 h[6];
    for (int k = 0; k < 6; ++k) {
        h[k] = unpackHalf2x16(grid[i].light[k]);
    }
    return Around(vec3(h[0], h[1].x), vec3(h[1].y, h[2]), vec3(h[3], h[4].x), vec3(h[4].y, h[5]));
}

void Add(inout Around to, Around a, float w) {
    to.c += a.c * w;
    to.x += a.x * w;
    to.y += a.y * w;
    to.z += a.z * w;
}

// What a surface that looks toward n takes in of it (over pi)
vec3 Falling(Around a, vec3 n) {
    return max(a.c + (a.x * n.x + a.y * n.y + a.z * n.z) * (2.0 / 3.0), vec3(0.0));
}

// (light from one side alone leans so far that the far side would take in less than none: black. It keeps a sixth of the average)
void Straighten(inout Around a) {
    vec3 lean = sqrt(a.x * a.x + a.y * a.y + a.z * a.z) * (2.0 / 3.0);
    vec3 keep = min(vec3(1.0), a.c * 0.84 / max(lean, vec3(1e-6)));
    a.x *= keep;
    a.y *= keep;
    a.z *= keep;
}

// The light at p, on a surface that looks toward n: from the finest box that has it, over its last cells from the next one
// (`toward`: to the eye, or back along a ray)
Around GridLight(vec3 p, vec3 n, vec3 toward) {
    Around sum = Around(vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0));
    float left = 1.0;
    float outside = 0.0;
    for (int box = 0; box < kBoxes && left > 0.01; ++box) {
        float step = GridStep(box);
        ivec3 corner = GridCorner(box);
        // (out of the surface mostly toward the eye: a flat triangle's own direction jumps at its edges, and the light would with it)
        vec3 from = p + normalize(n * 0.35 + toward) * (step * 0.25);
        vec3 g = from / step;
        vec3 in_side = min(g - vec3(corner), vec3(corner + kSide - 1) - g);
        float fade = clamp(min(in_side.x, min(in_side.y, in_side.z)) * 0.5, 0.0, 1.0);
        if (box == kBoxes - 1) {
            outside = 1.0 - fade;
        }
        if (fade <= 0.0) {
            continue;
        }
        ivec3 base = ivec3(floor(g));
        vec3 f = g - vec3(base);
        Around here = Around(vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0));
        float total = 0.0;
        for (int k = 0; k < 8; ++k) {
            ivec3 o = ivec3(k & 1, (k >> 1) & 1, (k >> 2) & 1);
            ivec3 cell = base + o;
            uint i = GridIndex(box, cell);
            uint state = grid[i].state;
            if (grid[i].key != GridKey(box, cell) || (state & 255u) == 0u || (state & kFull) != 0u) {
                continue;
            }
            vec3 t = mix(1.0 - f, f, vec3(o));
            vec3 at = vec3(cell) * step;
            // (a point behind the surface counts little: it sees the light on its other side)
            float facing = dot(normalize(at - p + n * 0.001), n) * 0.5 + 0.5;
            vec3 to = from - at;
            float away = length(to);
            vec2 seen = Sight(i, to / max(away, 1e-4));
            float share = away / GridReach(step);
            float clear = 1.0;
            if (share > seen.x) {
                // (Chebyshev: at most how much of what lies that way is farther off than this)
                float spread = max(seen.y - seen.x * seen.x, 0.0004);
                float over = share - seen.x;
                clear = spread / (spread + over * over);
                clear = max(clear * clear * clear, 0.0005);
            }
            float w = (t.x * t.y * t.z + 0.001) * (facing * 0.6 + 0.4) * clear * min(float(state & 255u) * 0.25, 1.0);
            Add(here, Unpack(i), w);
            total += w;
        }
        if (total > 0.0) {
            float share = left * fade * smoothstep(0.0, 0.02, total);
            Add(sum, here, share / total);
            left -= share;
        }
    }
    float found = 1.0 - left;
    if (found > 0.001) {
        sum.c /= found;
        sum.x /= found;
        sum.y /= found;
        sum.z /= found;
        Straighten(sum);
    }
    // (past the last box, and before anything is traced: the sky's)
    float sky_share = found > 0.001 ? outside : 1.0;
    if (sky_share > 0.0) {
        Around open = Around(textureLod(sky, n, 5.0).xyz * pc.params.w, vec3(0.0), vec3(0.0), vec3(0.0));
        Around mixed = Around(vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0));
        Add(mixed, sum, 1.0 - sky_share);
        Add(mixed, open, sky_share);
        return mixed;
    }
    return sum;
}

#if defined(GRID_TRACE)

shared vec4 ray_dir[64];    // w how far, as a share of the reach
shared vec4 ray_light[64];  // w 0: it met something from behind

void main() {
    // Which point: every box's share of its points this frame (GRID all: every point at once)
    uint id = gl_WorkGroupID.y * 256u + gl_WorkGroupID.x;
    bool all_points = (pc.debug.z & 4u) != 0u;
    int box = 0;
    uint every = 1u;
    for (;; ++box) {
        if (box == kBoxes) {
            return;
        }
        every = all_points ? 1u : kEvery[box];
        if (id < kPoints / every) {
            break;
        }
        id -= kPoints / every;
    }
    uint local = id * every + (pc.info.z + Hash(id)) % every;
    ivec3 slot = ivec3(int(local) % kSide.x, (int(local) / kSide.x) % kSide.y, int(local) / (kSide.x * kSide.y));
    float step = GridStep(box);
    ivec3 corner = GridCorner(box);
    ivec3 cell = corner + ((slot - corner) & (kSide - 1));
    uint index = GridIndex(box, cell);
    uint key = GridKey(box, cell);
    vec3 at = vec3(cell) * step;
    float reach = GridReach(step);

    // 64 directions spread evenly over the sphere, turned a new way each time
    uint turn = Hash(index ^ Hash(pc.info.z));
    vec3 pole = vec3(0.0);
    {
        float z = Random(turn) * 2.0 - 1.0, a = Random(turn) * 6.28318531;
        pole = vec3(sqrt(1.0 - z * z) * vec2(cos(a), sin(a)), z);
    }
    vec3 side = normalize(abs(pole.y) < 0.9 ? cross(pole, vec3(0.0, 1.0, 0.0)) : cross(pole, vec3(1.0, 0.0, 0.0)));
    vec3 other = cross(pole, side);
    float start = Random(turn) * 6.28318531;
    uint i = gl_LocalInvocationIndex;
    float up = 1.0 - (float(i) + 0.5) / 32.0;
    float round_it = start + float(i) * 2.39996323;
    vec3 dir = normalize(pole * up + (side * cos(round_it) + other * sin(round_it)) * sqrt(max(0.0, 1.0 - up * up)));

    uint seed = Hash(index * 64u + i) ^ Hash(pc.info.z * 7919u + 11u);
    Hit h = TraceClosest(at, dir, 10000.0, -1, false);
    vec4 light;
    float far = reach;
    if (!h.hit) {
        light = vec4(Sky(dir), 1.0);
    } else if (!h.front && (h.flags & (kAlphaTested | kStandIn | kWaterfall | kEmitter)) == 0u) {
        light = vec4(0.0);
        far = h.t * 0.2;  // (from within: next to nothing is seen that way)
    } else {
        far = h.t;
        if ((h.flags & kEmitter) != 0u) {
            light = vec4(Albedo(h) * h.emission, 1.0);
        } else {
            // (what comes to the hit is the grid's own light from the frames before: every bounce adds up)
            vec3 lit_normal = (h.flags & kWaterfall) != 0u ? vec3(0.0, 1.0, 0.0) : h.normal;
            vec3 albedo = Albedo(h);
            light = vec4(Reflectance(albedo) * Direct(h, lit_normal, seed) + min(albedo * min(pc.look.z, 1.25), vec3(0.8)) * Falling(GridLight(h.pos, lit_normal, -dir), lit_normal), 1.0);
        }
        float peak = max(light.r, max(light.g, light.b));
        light.rgb *= peak > 16.0 ? 16.0 / peak : 1.0;
    }
    if (any(isnan(light)) || any(isinf(light))) {
        light = vec4(0.0);
    }
    ray_dir[i] = vec4(dir, min(far / reach, 1.0));
    ray_light[i] = light;
    bool known = grid[index].key == key && !all_points;
    uint times = known ? grid[index].state & 255u : 0u;
    memoryBarrierShared();
    barrier();

    // How far it sees toward this direction
    vec3 toward = FromOctahedral((vec2(i & 7u, i >> 3u) + 0.5) / 8.0);
    vec2 seen = vec2(0.0);
    float total = 0.0;
    for (uint k = 0u; k < 64u; ++k) {
        float w = pow(max(dot(ray_dir[k].xyz, toward), 0.0), 40.0);
        seen += vec2(ray_dir[k].w, ray_dir[k].w * ray_dir[k].w) * w;
        total += w;
    }
    seen = total > 1e-4 ? seen / total : vec2(1.0);
    float keep = 1.0 - max(1.0 / float(times + 1u), 0.05);
    uint texel = index * 64u + i;
    if (times > 0u) {
        seen = mix(seen, unpackHalf2x16(sight[texel]), keep);
    }
    sight[texel] = packHalf2x16(seen);

    if (i != 0u) {
        return;
    }
    // (one invocation: the light round it)
    Around now = Around(vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0));
    float open = 0.0;
    for (uint k = 0u; k < 64u; ++k) {
        vec3 c = ray_light[k].rgb;
        vec3 d = ray_dir[k].xyz * 3.0;
        now.c += c;
        now.x += c * d.x;
        now.y += c * d.y;
        now.z += c * d.z;
        open += ray_light[k].w;
    }
    bool full = open < 48.0;
    Around stored = Around(vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0));
    if (!full) {
        Add(stored, now, 1.0 / open);
        if (times > 0u && (grid[index].state & kFull) == 0u) {
            Around before = Unpack(index);
            Around both = Around(vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0));
            Add(both, before, keep);
            Add(both, stored, 1.0 - keep);
            stored = both;
        }
    }
    grid[index].light[0] = packHalf2x16(stored.c.rg);
    grid[index].light[1] = packHalf2x16(vec2(stored.c.b, stored.x.r));
    grid[index].light[2] = packHalf2x16(stored.x.gb);
    grid[index].light[3] = packHalf2x16(stored.y.rg);
    grid[index].light[4] = packHalf2x16(vec2(stored.y.b, stored.z.r));
    grid[index].light[5] = packHalf2x16(stored.z.gb);
    grid[index].state = min(times + 1u, 255u) | (full ? kFull : 0u);
    grid[index].key = key;
}

#else

vec3 YCoCg(vec3 c) {
    return vec3(dot(c, vec3(0.25, 0.5, 0.25)), dot(c, vec3(0.5, 0.0, -0.5)), dot(c, vec3(-0.25, 0.5, -0.25)));
}

void main() {
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    if (p.x >= int(pc.info.x) || p.y >= int(pc.info.y)) {
        return;
    }
    float depth = Depth(p);
#if defined(FIELD)
    // (no shadow is traced: the colour pass takes the sun's from its maps and reads here only which surface the light was worked out for)
    if ((pc.debug.z & 8u) != 0u) {
        imageStore(mask_out, p, vec4(-1.0, depth, 16777215.0, 511.0));
    }
#endif
    if (depth <= 0.0) {
        imageStore(gi_out, p, vec4(0.0));
        imageStore(gi_dir, p, vec4(0.0));
        return;
    }
    vec3 pos = WorldPos(p, depth);
    vec3 to_camera = pc.camera.xyz - pos;
    vec3 n = cross(Step(p, depth, pos, ivec2(1, 0)), Step(p, depth, pos, ivec2(0, 1)));
    float n_len = length(n);
    n = n_len > 1e-12 ? n / n_len : normalize(to_camera);
    n = dot(n, to_camera) < 0.0 ? -n : n;
    Around a = GridLight(pos, n, normalize(to_camera));
    // (envobject.frag's RtGiResolve: a third of SH0's Y and SH1 along the surface's own normal; the colour as it is on the whole, and in the
    // fourth channels how much of it changes from what looks down to what looks up: the pixel's own direction is a flat triangle's)
    vec3 whole = YCoCg(max(a.c, vec3(0.0))), up = YCoCg(Falling(a, vec3(0.0, 1.0, 0.0))), down = YCoCg(Falling(a, vec3(0.0, -1.0, 0.0)));
    float y = max(YCoCg(a.c).x, 0.0) * pc.look.x;
    vec2 co_cg = whole.yz / max(whole.x, 1e-6);
    vec2 change = (up.yz / max(up.x, 1e-6) - down.yz / max(down.x, 1e-6)) * 0.5;
    const vec3 kY = vec3(0.25, 0.5, 0.25);
    imageStore(gi_out, p, vec4(vec3(1.0, co_cg) * (3.0 * y), change.x));
    imageStore(gi_dir, p, vec4(vec3(dot(a.x, kY), dot(a.y, kY), dot(a.z, kY)) * (pc.look.x * 2.0 / 3.0), change.y));
}

#endif
