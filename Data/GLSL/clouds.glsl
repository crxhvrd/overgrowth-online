// Overgrowth Online: the volumetric clouds of a live sky (Source/Graphics/clouds.cpp). Needs natural_sky.glsl's air before it, and
// CLOUD_VOLUME(p, lod), CLOUD_WEATHER(p, lod): the two noise textures (cloud_noise.h), repeating.
// Tools/clouds compiles this file as C++ to preview it: no swizzles of more than one component, floats written with a point.
struct CloudSky {
    // The clouds: cover (the share of the sky, 0 .. 1), kind (0 a flat layer, 0.25 rolls, 0.5 fair-weather heaps, 0.75 towers,
    // 1 thunderheads), foot (metres above the ground), and how far they are dissolved (1: none). Two of them while the weather
    // changes: the old ones go from their rims inward as the new ones gather. (One shape bent into the other boiled.)
    vec4 one;
    vec4 other;
    float cover;    // between the two, for the light
    float kind;
    float base;
    float dark;     // 0 white .. 1 heavy with rain
    float streaks;  // high ice clouds, 0 .. 1
    vec2 drift;     // how far the wind has carried them, metres
    float growth;   // how far they have grown out of themselves, metres
    vec2 lean;      // the wind's direction: the tops are ahead of the foot
    vec3 eye;       // the camera, metres (its height over the ground's level)
    vec4 front;     // weather_front.glsl's: how far each of the two is dissolved then depends on the place
    vec2 darks;     // `dark` of the one and of the other
    vec3 star;      // toward the sun, wherever it is: under the horizon too
    vec3 moon;      // toward the moon
    vec4 power;     // how bright it all is by the sun (1 the day; more at dusk: eyes open wide), the moon, the stars; the moon's beam
};

const float kCloudEarth = 6360e3;
const float kCloudFar = 70000.0;    // farther the haze has them
const float kVolumeSize = 5600.0;   // one tile of the volume, metres
const float kDetailSize = 1130.0;
const float kShredSize = 263.0;
const float kWeatherSize = 46000.0;

float cloud_sat(float x) {
    return clamp(x, 0.0, 1.0);
}

float cloud_ramp(float x, float from, float to) {
    return clamp((x - from) / (to - from), 0.0, 1.0);
}

float cloud_tall(float kind) {
    return 420.0 * exp(kind * 3.0);  // 420, 890, 1880, 3990, 8440
}

float cloud_top(float kind) {
    return cloud_tall(min(1.0, kind + 0.14));
}

// Where there are any at all, metres above the ground
float cloud_lowest(CloudSky c) {
    return min(c.one.w < 1.0 ? c.one.z : 1e5, c.other.w < 1.0 ? c.other.z : 1e5);
}

float cloud_highest(CloudSky c) {
    return max(c.one.w < 1.0 ? c.one.z + cloud_top(c.one.y) : 0.0, c.other.w < 1.0 ? c.other.z + cloud_top(c.other.y) : 0.0);
}

// Density 0 .. 1 of the clouds `these` at `p` (metres, x and z from the map's middle), `h` metres above their foot
float cloud_part(CloudSky c, vec4 these, vec3 p, float h, float lod, bool fine) {
    if (h <= 0.0) return 0.0;
    vec2 at = vec2(p.x, p.z) - c.drift;
    // (the fields drift a little slower than their heaps: clouds rise at one end of a field and dissolve at the other)
    vec4 field = CLOUD_WEATHER((at + c.drift * 0.12) * (1.0 / kWeatherSize), 0.0);
    float kind = clamp(these.y + (field.z - 0.5) * 0.28, 0.0, 1.0);
    float heaped = smoothstep(0.15, 0.45, kind);
    float storm = smoothstep(0.80, 0.97, kind);
    float stands = mix(field.y, field.x, heaped * (1.0 - 0.75 * storm));  // (a storm's towers are few and wide)
    // (heaps fill only the middle of where they may stand: more room for the same share of sky)
    float from = 1.0 - these.x * mix(1.0, 1.32, heaped);
    float inside = cloud_ramp(stands, from, from + mix(0.22, 0.62, heaped));
    float full = smoothstep(0.75, 1.0, these.x);  // (a closed sky has no holes at all)
    inside = max(inside, full * 0.75);
    if (inside <= 0.0) return 0.0;

    float tall = cloud_tall(kind) * mix(0.55 + 0.95 * field.x, 0.35 + 0.65 * inside, heaped);  // (a layer: thick here, thin there)
    float up = h / tall;
    if (up <= 0.0 || up >= 1.0) return 0.0;

    // How much of the noise is cloud, by height: a flat foot, rounded heads; the thunderheads spread out under the ceiling
    float heap = 1.12 - 0.92 * pow(up, 1.4);  // (joined at the foot, single heads above)
    float sheet = 1.0 - smoothstep(0.55, 1.0, up);
    float anvil = max(1.0 - 0.45 * smoothstep(0.05, 0.45, up), smoothstep(0.62, 0.80, up) * 1.25) * (1.0 - smoothstep(0.90, 1.0, up));
    float reach = mix(mix(sheet, heap, heaped), anvil, storm);
    float amount = pow(inside, mix(0.60, 0.35, storm * smoothstep(0.6, 0.85, up))) * reach * (1.0 - these.w);

    vec2 blown = at - c.lean * (h * 0.35);
    vec3 q = vec3(blown.x, h - c.growth, blown.y);
    vec4 n = CLOUD_VOLUME(q * (1.0 / kVolumeSize), lod);
    // (the foot isn't cut with a knife: it hangs lower where the cloud is heavier, in folds)
    float foot = mix(60.0, 150.0, heaped);
    amount *= smoothstep(0.0, 1.0, (h - (0.75 - n.y) * foot * 0.9) / foot);
    float shape = mix(n.x * 0.80 + n.y * 0.20, n.x * 0.62 + n.y * 0.38, heaped);
    float thin = 1.0 - min(amount, 1.0) * mix(0.98, mix(0.82, 0.93, storm), heaped);
    float d = (shape - thin) / max(1.0 - thin, 0.05);
    if (d <= 0.0) return 0.0;

    if (fine) {
        // Bitten out of the rim: round billows above, torn shreds at the foot
        // (the finer noise stirred by the coarser: curls, not a grid of balls)
        vec3 stirred = vec3(q.x, h - c.growth * 2.2, q.z) + (vec3(n.w, n.y, n.z) - 0.5) * 260.0;
        vec4 m = CLOUD_VOLUME(stirred * (1.0 / kDetailSize), lod);
        float billow = cloud_ramp(m.x * 0.25 + m.y * 0.45 + m.z * 0.30, 0.15, 0.85);
        float torn = smoothstep(0.03, 0.10, up);  // (sharply from one to the other: half of each is neither)
        float bite = mix(billow, 1.0 - billow, torn);
        d -= bite * mix(0.22, 0.72, heaped) * (1.0 - 0.9 * smoothstep(0.1, 1.1, d));
        if (d <= 0.0) return 0.0;
        if (lod < 1.0) {  // (and near ones finer still)
            stirred = stirred + (vec3(m.w, m.y, m.z) - 0.5) * 70.0;
            vec4 k = CLOUD_VOLUME(vec3(stirred.x, stirred.y - c.growth * 1.3, stirred.z) * (1.0 / kShredSize), lod + 0.7);
            float shred = cloud_ramp(k.x * 0.25 + k.y * 0.45 + k.z * 0.30, 0.15, 0.85);
            d -= mix(shred, 1.0 - shred, torn) * 0.28 * (1.0 - 0.8 * smoothstep(0.1, 0.8, d)) * (1.0 - lod);
            if (d <= 0.0) return 0.0;
        }
    }
    // (thicker with height inside a heap, wispy at the very foot)
    return cloud_sat(d * mix(1.4, 3.0, heaped)) * mix(0.45, 0.55 + 0.45 * smoothstep(0.0, 0.25, up), heaped) * smoothstep(0.0, 0.35, 1.0 - these.w);
}

// ... of all there are, `high` metres above the ground
float cloud_density(CloudSky c, vec3 p, float high, float lod, bool fine) {
    float d = 0.0;
    vec4 one = c.one, other = c.other;
    if (c.front.w > 0.0) {
        vec2 gone = front_gone(c.front, vec2(p.x, p.z));
        one.w = gone.x;
        other.w = gone.y;
    }
    if (one.w < 1.0) d = cloud_part(c, one, p, high - one.z, lod, fine);
    if (other.w < 1.0) d = max(d, cloud_part(c, other, p, high - other.z, lod, fine));
    return d;
}

float cloud_lobe(float mu, float g) {
    return (1.0 - g * g) / (4.0 * 3.14159265 * pow(max(1.0 + g * g - 2.0 * g * mu, 1e-4), 1.5));
}

// Metres above sea level at `t` along `d`, over a round Earth, from `height` up
float cloud_height(vec3 d, float t, float height) {
    return height + d.y * t + (1.0 - d.y * d.y) * t * t / (2.0 * kCloudEarth);
}

// Where a ray crosses the height `over` metres above the eye, going out through it; `bend`: how fast the Earth falls away under it
float cloud_reach(float up, float bend, float over) {
    float root = sqrt(up * up + 4.0 * bend * over);
    return up >= 0.0 ? 2.0 * over / max(up + root, 1e-9) : (root - up) / (2.0 * bend);
}

// Between what distances a ray is at the clouds' heights: from under them, from among them, from above
vec2 cloud_span(float eye, float up, float low, float high) {
    float bend = max((1.0 - up * up) / (2.0 * kCloudEarth), 1e-11);
    if (eye < low) return vec2(cloud_reach(up, bend, low - eye), cloud_reach(up, bend, high - eye));
    float start = 0.0;
    if (eye > high) {
        float root = up * up - 4.0 * bend * (eye - high);
        if (up >= 0.0 || root <= 0.0) return vec2(0.0);
        root = sqrt(root);
        start = 2.0 * (eye - high) / (root - up);
        float under = up * up - 4.0 * bend * (eye - low);
        return vec2(start, under > 0.0 ? 2.0 * (eye - low) / (sqrt(under) - up) : (root - up) / (2.0 * bend));
    }
    float under = up * up - 4.0 * bend * (eye - low);
    return vec2(0.0, up < 0.0 && under > 0.0 ? 2.0 * (eye - low) / (sqrt(under) - up) : cloud_reach(up, bend, high - eye));
}

// The clouds along `d`: their light (what passes the air between is the caller's), `clear` what is seen through, `away` how far
vec3 cloud_march(CloudSky c, vec3 d, vec3 sun, vec3 sun_light, vec3 sky_light, vec3 ground_light, float night, float jitter, int steps, OUT(float) clear, OUT(float) away) {
    clear = 1.0;
    away = 0.0;
    float lowest = cloud_lowest(c), top = cloud_highest(c) - lowest;
    if (top <= 0.0) return vec3(0.0);
    vec2 span = cloud_span(c.eye.y, d.y, lowest, lowest + top);
    float start = span.x, stop = min(span.y, kCloudFar);
    if (start >= stop) return vec3(0.0);
    stop = min(stop, start + max(16000.0, top * 3.5));

    float mu = dot(d, sun);
    vec3 light = vec3(0.0);
    float weight = 0.0, seen = 0.0;
    float t = start + (start > 100.0 ? max(60.0, start * 0.02) : 10.0) * jitter;
    float extinct = mix(0.030, 0.045, c.dark);
    // (steps as long as they look: the same few pixels near and far. `steps` 64: 60 metres at 3 km)
    float fineness = 64.0 / float(steps);
    int empty = 0;
    bool close_up = false;
    for (int i = 0; i < steps * 4; ++i) {
        if (t >= stop || clear < 0.01) break;
        float coarse = max(60.0, t * 0.02) * fineness;
        vec3 p = c.eye + d * t;
        float h = cloud_height(d, t, c.eye.y);
        float lod = clamp(log2(max(t, 1.0) * (1.0 / 9000.0)), 0.0, 3.0);
        if (!close_up) {
            // (long steps until something is near, then back one and short ones)
            if (cloud_density(c, p, h, lod + 1.0, false) > 0.0) {
                close_up = true;
                empty = 0;
                t = max(start, t - coarse * 0.75);
            } else {
                t += coarse;
            }
            continue;
        }
        // (longer the less is left to see; short around the camera, in among them)
        float step_len = min(coarse * mix(0.35, 0.8, 1.0 - clear), 8.0 + t * 0.07);
        float density = cloud_density(c, p, h, lod, true);
        if (density <= 0.0) {
            empty += 1;
            if (empty > 5) close_up = false;
            t += step_len;
            continue;
        }
        empty = 0;
        // The sunlight's way in
        float shade = 0.0, reach = 40.0, along = 0.0;
        for (int k = 0; k < 6; ++k) {
            along += reach;
            vec3 s = p + sun * (along - reach * 0.5);
            shade += cloud_density(c, s, h + sun.y * (along - reach * 0.5), lod + float(k) * 0.35, k < 2) * reach;
            reach *= 1.9;
        }
        float depth = shade * extinct;
        // Scattered once, then more and more often: each time dimmer, reaching deeper, from any side
        float direct = 0.0, power = 1.0, thinner = 1.0, spread = 1.0;
        for (int k = 0; k < 4; ++k) {
            direct += power * exp(-depth * thinner) * mix(cloud_lobe(mu, -0.18 * spread), cloud_lobe(mu, 0.80 * spread), 0.55);
            power *= mix(0.50, 0.24, night);  // (by night only the moon's side shows: what comes through is less than an eye sees)
            thinner *= 0.36;
            spread *= 0.55;
        }
        // (a cloud's rim, freshly bitten, sends less back than its body: the hollows stay dark, seen away from the sun)
        float powder = 1.0 - exp(-(density * 90.0 + shade) * extinct * 2.0);
        direct *= mix(1.0, mix(0.55, 1.0, powder), 0.5 - 0.5 * mu);

        float dark = c.dark, base = c.base, kind = c.kind;
        if (c.front.w > 0.0) {  // (each side of a front has its own look)
            float passed_by = front_passed(c.front, vec2(p.x, p.z));
            dark = mix(c.darks.x, c.darks.y, passed_by);
            base = mix(c.one.z, c.other.z, passed_by);
            kind = mix(c.one.y, c.other.y, passed_by);
        }
        float up = cloud_sat((h - base) / (cloud_top(kind) * 0.8));
        float open = exp(-density * extinct * 60.0);
        vec3 around = sky_light * (0.22 + 0.78 * sqrt(up)) * mix(0.60, 1.0, open) + ground_light * (1.0 - up) * 0.6;
        vec3 here = (sun_light * vec3(0.90, 1.03, 1.05) * direct * 1.3 + around) * mix(1.0, 0.36, dark * (1.0 - 0.6 * up));

        float passed = exp(-density * extinct * step_len);
        float part = clear * (1.0 - passed);
        light += here * part;
        seen += t * part;
        weight += part;
        clear *= passed;
        t += step_len;
    }
    if (weight > 1e-4) away = seen / weight;
    // (nothing cut off sharply at the far end)
    float fade = 1.0 - smoothstep(0.75, 1.0, away / kCloudFar);
    clear = mix(1.0, clear, fade);
    return light * fade;
}

// The high streaks of ice, 8 km up: how much of the sky behind they cover
float cloud_streaks(CloudSky c, vec3 d) {
    float t = cloud_reach(max(d.y, 0.0), max((1.0 - d.y * d.y) / (2.0 * kCloudEarth), 1e-11), max(8000.0 - c.eye.y, 300.0));
    vec2 at = (vec2(c.eye.x, c.eye.z) + vec2(d.x, d.z) * t - c.drift * 1.6) * 0.00004;
    vec2 along = c.lean, across = vec2(-c.lean.y, c.lean.x);
    at = vec2(dot(at, along), dot(at, across));
    float bend = sky_fbm(vec3(at.x * 1.3, at.y * 1.3, 4.0), 3) - 0.5;
    float wisps = sky_fbm(vec3(at.x * 1.6 + bend * 0.8, at.y * 10.0 + bend * 2.2, 0.7), 6);
    float patches = smoothstep(0.62 - 0.40 * c.streaks, 0.90 - 0.40 * c.streaks, sky_fbm(vec3(at.x * 0.9, at.y * 0.9, 9.0), 3));
    return smoothstep(0.42, 0.95, wisps) * patches * 0.75 * smoothstep(0.0, 0.10, d.y) * smoothstep(0.0, 0.1, c.streaks);
}

// The light of the sun or the moon up there, and the open sky's overhead: the same for the whole sky (clouds.vert)
void cloud_lights(CloudSky c, vec3 sun, OUT(vec3) sun_light, OUT(vec3) sky_light) {
    vec3 through = vec3(0.0);
    sun_light = sky_beam(sun, c.star, c.power);
    sky_light = sky_both(vec3(0.0, 1.0, 0.0), c.star, c.moon, c.power, 1e9, through);
}

// How much of the sun gets through the clouds to the ground, where its beam meets height 0 at `at`; `sun`: toward it, not too low
float cloud_shade(CloudSky c, vec2 at, vec3 sun) {
    float low = cloud_lowest(c), high = cloud_highest(c);
    if (high <= low) return 1.0;
    float longer = 1.0 / sun.y, part = (high - low) / 20.0, depth = 0.0;
    for (int i = 0; i < 20; ++i) {
        float h = low + (float(i) + 0.5) * part;
        depth += cloud_density(c, vec3(at.x + sun.x * longer * h, h, at.y + sun.z * longer * h), h, 1.0, true);
        if (depth * part * longer > 400.0) break;
    }
    return exp(-depth * part * longer * 0.02);
}

// (natural_sky's, for the blue; a closed sky is grey, and would turn pink)
vec3 cloud_tone(CloudSky c) {
    return mix(kSkyTint, vec3(1.03, 0.99, 1.0), smoothstep(0.55, 1.0, c.cover));
}

// The sky behind the clouds, with the high ice; `clear`: how much of what is behind that is seen (the sun's disc)
vec3 cloud_open_sky(CloudSky c, vec3 d, vec3 sun, vec3 sun_light, vec3 sky_light, OUT(float) clear) {
    d = normalize(vec3(d.x, max(d.y, 0.0005), d.z));
    vec3 through = vec3(0.0);
    #if defined(OPEN)
        vec3 sky = sky_seen(sky_both(d, c.star, c.moon, c.power, 1e9, through), d.y, c.star.y);
    #else
        vec3 sky = sky_deep(sky_both(d, c.star, c.moon, c.power, 1e9, through), d.y, c.star.y);
    #endif
    float mu = dot(d, sun);
    float ice = c.streaks > 0.0 ? cloud_streaks(c, d) : 0.0;
    sky = mix(sky, sun_light * vec3(0.92, 1.03, 1.04) * (0.075 + 0.52 * cloud_lobe(mu, 0.55)) + sky_light * 0.6, ice);
    clear = 1.0 - 0.7 * ice;
    return sky * cloud_tone(c);
}

// The clouds alone, to be added to what is behind them times `clear`; `away`: how far they are, metres
// night: 1 darkens them as night_sky.glsl does the sky behind (0: as they light the land)
vec3 cloud_layer(CloudSky c, vec3 d, vec3 sun, vec3 sun_light, vec3 sky_light, float night, float jitter, int steps, OUT(float) clear, OUT(float) away) {
    // (under a closed sky less light comes from above and off the ground)
    float closed = smoothstep(0.55, 1.0, c.cover);
    vec3 around = sky_light * 1.1 + sun_light * vec3(0.016, 0.020, 0.024) * mix(0.5, 1.4, closed);  // (the horizon's light too)
    vec3 ground = (sun_light * max(sun.y, 0.0) * mix(1.0, 0.25, closed) + sky_light) * vec3(0.060, 0.062, 0.045);
    around *= mix(vec3(1.0), vec3(0.93, 1.01, 1.07), smoothstep(0.10, 0.35, sun.y));     // (by day the shaded sides are cool, the sunny ones a little warm)
    around = mix(around, vec3(dot(around, vec3(0.30, 0.55, 0.15))) * 0.045, night);
    ground *= mix(1.0, 0.10, night);
    vec3 light = cloud_march(c, d, sun, sun_light * mix(1.0, 0.70, night), around, ground, night, jitter, steps, clear, away);
    if (clear >= 1.0) return vec3(0.0);
    vec3 through = vec3(0.0);
    vec3 air = sky_both(normalize(vec3(d.x, max(d.y, 0.0005), d.z)), c.star, c.moon, c.power, max(away, 10.0), through);
    // (the air under a closed sky is in its shade)
    air = air * mix(1.0, 0.45, closed * (0.4 + 0.6 * c.dark));
    // (night_air.glsl's NightAir)
    vec3 dim = mix(vec3(dot(air, vec3(0.2126, 0.7152, 0.0722))), air, 0.20) * mix(0.17, 0.065, smoothstep(-0.02, 0.35, d.y));
    air = mix(air, dim, night);
    return (light * through + air * (1.0 - clear)) * cloud_tone(c);
}

// The whole sky along `d`: the land's light
vec3 cloud_sky(CloudSky c, vec3 d, vec3 sun, vec3 sun_light, vec3 sky_light, float jitter, int steps, OUT(float) clear) {
    float seen = 1.0, away = 0.0;
    vec3 sky = cloud_open_sky(c, d, sun, sun_light, sky_light, clear);
    vec3 clouds = cloud_layer(c, d, sun, sun_light, sky_light, 0.0, jitter, steps, seen, away);
    clear *= seen;
    return sky * seen + clouds;
}
