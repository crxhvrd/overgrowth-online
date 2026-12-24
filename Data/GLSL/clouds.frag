#version 150
#extension GL_ARB_shading_language_420pack : enable
// Overgrowth Online: the live sky (Source/Graphics/clouds.h).
// The clouds themselves, each frame from the camera, wherever it is:
//   MARCH: a quarter of the picture's pixels, others every frame: their light and in alpha how much is seen through; how far they are
//   GATHER: those and the last frames' into the whole of it, each piece of cloud where it was then
//   LAY: that over the sky, before any of the scene is drawn; from up among them over the scene, before what lies behind them
// The sky's maps (cloud_dome.glsl), a tile a frame:
//   TILE #OPEN: the open sky behind the clouds; TILE: with them, for the land's light
//   SHADE: how much of the sun the ground gets through them (envobject.frag's CloudShadow), a slice a frame
//   CUBE: that one into a face of the cube map the land takes its light from
#include "cloud_dome.glsl"
#if defined(MARCH) || defined(GATHER) || defined(LAY)
#include "cloud_view.glsl"
#endif

#if defined(CUBE)

uniform sampler2D tex0;  // the two maps
uniform sampler2D tex1;
uniform float live_blend;
in vec3 direction;

#pragma bind_out_color
out vec4 out_color;

void main() {
    vec3 d = normalize(direction);
    vec2 at = dome_uv(normalize(vec3(d.x, max(d.y, 0.01), d.z)));
    out_color = vec4(mix(textureLod(tex0, at, 0.0).rgb, textureLod(tex1, at, 0.0).rgb, live_blend), 1.0);
}

#elif defined(GATHER)

uniform sampler2D tex0;  // this frame's
uniform sampler2D tex1;  // how far (kilometres, times how much of it is cloud)
uniform sampler2D tex2;  // the picture so far
uniform vec4 gather;     // its size, this frame's pixel of each four
uniform float gathered;  // 0: nothing to go on from

#pragma bind_out_color
out vec4 out_color;
#pragma bind_out_vel
out vec4 out_vel;

// (Catmull-Rom: read again every frame, a plain blend would wash it out)
vec4 before(vec2 uv) {
    vec2 at = uv * gather.xy, mid = floor(at - 0.5) + 0.5, f = at - mid;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f), w12 = w1 + w2;
    vec2 a = (mid - 1.0) / gather.xy, b = (mid + w2 / w12) / gather.xy, c = (mid + 2.0) / gather.xy;
    vec4 sum = textureLod(tex2, vec2(b.x, a.y), 0.0) * w12.x * w0.y + textureLod(tex2, vec2(a.x, b.y), 0.0) * w0.x * w12.y
             + textureLod(tex2, b, 0.0) * w12.x * w12.y + textureLod(tex2, vec2(c.x, b.y), 0.0) * w3.x * w12.y
             + textureLod(tex2, vec2(b.x, c.y), 0.0) * w12.x * w3.y;
    return sum / (w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y);
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy), offset = ivec2(gather.zw), size = textureSize(tex0, 0);
    vec2 at = (vec2(p - offset) * 0.5 + 0.5) / vec2(size);
    vec4 now = textureLod(tex0, at, 0.0);
    float far = textureLod(tex1, at, 0.0).r;
    vec4 least = now, most = now;
    vec2 near = vec2(far, 1.0 - now.a);
    ivec2 mid = (p - offset + 1) / 2;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec4 n = texelFetch(tex0, clamp(mid + ivec2(x, y), ivec2(0), size - 1), 0);
            least = min(least, n);
            most = max(most, n);
            near += vec2(texelFetch(tex1, clamp(mid + ivec2(x, y), ivec2(0), size - 1), 0).r, 1.0 - n.a) * 0.02;
        }
    }
    out_color = now;
    // (how far as it is, not times how much: next to the thickness gathered over the frames that came out right before the camera
    // at the clouds' edges, specks of them over the trees. Where there is none, the nearest around; none at all: far)
    float away = near.y > 0.0005 ? clamp(near.x / near.y, 0.005, 60.0) * 1000.0 : 40000.0;
    out_vel = vec4(away * 0.001, 0.0, 0.0, 0.0);
    if (gathered < 0.5) return;
    vec3 was = view_was(normalize(view_ray(gl_FragCoord.xy / gather.xy)) * away);
    if (was.z <= 0.0 || was.x < 0.0 || was.y < 0.0 || was.x > 1.0 || was.y > 1.0) return;
    vec4 room = (most - least) * 0.25 + vec4(0.004);
    vec4 so_far = clamp(before(was.xy), max(least - room, vec4(0.0)), most + room);
    bool mine = (p.x & 1) == offset.x && (p.y & 1) == offset.y;
    out_color = mix(so_far, now, mine ? 0.35 : 0.02);
    out_color.a = clamp(out_color.a, 0.0, 1.0);
}

#elif defined(LAY)

uniform sampler2D tex0;  // the clouds
uniform sampler2D tex1;  // how far
uniform sampler2D tex2;  // the scene's depth
uniform vec3 tint;       // the sky's
uniform vec4 lay;        // the scene's size, its jitter (of the picture's width and height)
uniform float view_near;
uniform int among;        // 0: nothing of the scene is drawn yet
uniform vec4 flash_one;   // lightning in them (Source/Weather/storm.h): from the camera, how bright
uniform vec4 flash_two;
uniform float flash_day;  // by night they are dark: it needs less
uniform vec3 star;        // toward the sun

// A flash lights the cloud around it from inside: most of it nearby, a little of the whole
float flash_in(vec4 flash, vec3 at) {
    if (flash.w <= 0.0) return 0.0;
    vec3 off = at - flash.xyz;
    float d = dot(off, off);
    return flash.w * (1.0 / (1.0 + d / (650.0 * 650.0)) + 0.16 / (1.0 + d / (2600.0 * 2600.0)));
}

#pragma bind_out_color
out vec4 out_color;

void main() {
    vec2 uv = gl_FragCoord.xy / lay.xy - lay.zw;
    vec4 c = textureLod(tex0, uv, 0.0);
    float cloud = 1.0 - c.a;
    if (cloud < 0.002) discard;
    float depth = among != 0 ? texelFetch(tex2, ivec2(gl_FragCoord.xy), 0).r : 0.0;
    if (depth > 0.0) {  // (the sky has none)
        float away = textureLod(tex1, uv, 0.0).r * 1000.0, land = view_near / depth * length(view_ray(uv));
        float over = clamp((land - away * 0.85) / max(away * 0.3, 1.0), 0.0, 1.0);
        if (over <= 0.0) discard;
        c = mix(vec4(0.0, 0.0, 0.0, 1.0), c, over);
    }
    // (the march ends with a hundredth still seen through, and the sun's disc behind is sixty times white: it stood sharp before the
    // thickest clouds, user 12-24. The last of it goes, and the disc fades as the cloud over it thickens; its glow stays, put back here)
    c.a = max(0.0, c.a - 0.02) * (1.0 / 0.98);
    float off_star = acos(clamp(dot(normalize(view_ray(uv)), star), -1.0, 1.0));
    if (off_star < 0.032) {
        float left = c.a * mix(1.0, smoothstep(0.08, 0.75, c.a), smoothstep(0.032, 0.015, off_star));
        float low = smoothstep(-0.01, 0.35, star.y);
        c.rgb += (c.a - left) * (0.55 + 1.7 * exp(-off_star * 42.0)) * mix(vec3(1.0, 0.55, 0.26), vec3(1.0, 0.93, 0.80), low) * smoothstep(-0.13, 0.03, star.y);
        c.a = left;
    }
    // (their sunlit sides a little whiter than computed, for the eye)
    float bright = dot(c.rgb, vec3(0.2126, 0.7152, 0.0722)), sunny = smoothstep(0.46, 0.88, bright / cloud);
    out_color = vec4(mix(c.rgb, vec3(1.03, 1.0, 0.965) * bright, 0.3 * sunny) * tint, c.a);
    if (flash_one.w > 0.0) {
        vec3 at = normalize(view_ray(uv)) * textureLod(tex1, uv, 0.0).r * 1000.0;
        // (thicker parts stay darker: their own light, beside that around them, has the shape of the cloud)
        float around = 0.0;
        for (int i = 0; i < 4; ++i) {
            vec4 n = textureLod(tex0, uv + vec2((i & 1) * 2 - 1, (i & 2) - 1) * 0.035, 0.0);
            around += dot(n.rgb, vec3(0.2126, 0.7152, 0.0722)) / max(1.0 - n.a, 0.05) * 0.25;
        }
        float shape = clamp(1.0 + 1.8 * ((bright / cloud + 0.03) / (around + 0.03) - 1.0), 0.45, 1.8);
        out_color.rgb += vec3(0.80, 0.88, 1.0) * ((flash_in(flash_one, at) + flash_in(flash_two, at)) * cloud * shape * mix(0.10, 0.85, flash_day));
    }
}

#else

uniform sampler3D tex0;  // cloud_noise.h's volume
uniform sampler2D tex1;  // ... and weather
uniform vec3 sun_dir;
uniform vec3 eye;
uniform vec4 cloud_one;    // cover, kind, foot, how far dissolved
uniform vec4 cloud_other;  // ... the new weather's, while it changes
uniform vec4 cloud_shape;  // between the two: cover, kind, foot, dark
uniform vec4 cloud_wind;   // drift, lean
uniform vec4 cloud_front;  // weather_front.glsl's
uniform vec2 cloud_darks;  // the one's, the other's
uniform vec4 cloud_more;   // streaks, growth, the map's size in pixels, steps
uniform vec3 star;         // toward the sun, under the horizon too
uniform vec3 moon;         // toward the moon
uniform vec4 star_power;   // CloudSky's power
uniform float turn;        // another grain every time round

#include "natural_sky.glsl"

#define OUT(T) out T
#define CLOUD_VOLUME(p, lod) textureLod(tex0, p, lod)
#define CLOUD_WEATHER(p, lod) textureLod(tex1, p, lod)
#include "weather_front.glsl"
#include "clouds.glsl"

flat in vec3 sun_light;
flat in vec3 sky_light;

#pragma bind_out_color
out vec4 out_color;
#if defined(SHADE)
uniform vec4 shade_map;  // its middle (as the wind has moved the clouds), a pixel's size, all of it, metres
uniform vec4 shade_from; // where the shadows are kept beside the sun's beams, the mean light, how much of that alone
#endif
#if defined(MARCH)
uniform vec4 gather;  // the whole picture's size, this frame's pixel of each four
#pragma bind_out_vel
out vec4 out_vel;
#endif

void main() {
    CloudSky c;
    c.one = cloud_one;
    c.other = cloud_other;
    c.cover = cloud_shape.x;
    c.kind = cloud_shape.y;
    c.base = cloud_shape.z;
    c.dark = cloud_shape.w;
    c.drift = cloud_wind.xy;
    c.lean = cloud_wind.zw;
    c.streaks = cloud_more.x;
    c.growth = cloud_more.y;
    c.eye = eye;
    c.front = cloud_front;
    c.darks = cloud_darks;
    c.star = normalize(star);
    c.moon = moon;
    c.power = star_power;
#if defined(SHADE)
    // (the map goes with the clouds and repeats: each of its places is the one nearest the camera)
    vec2 at = gl_FragCoord.xy * shade_map.z;
    at += round((shade_map.xy - at) / shade_map.w) * shade_map.w + c.drift;
    out_color = vec4(mix(cloud_shade(c, at + shade_from.xy, sun_dir), shade_from.z, shade_from.w), 0.0, 0.0, 1.0);
    return;
#endif
    // (interleaved gradient noise: neighbours start their steps evenly apart)
    float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy + 5.588238 * turn, vec2(0.06711056, 0.00583715))));
    float clear = 1.0;
#if defined(MARCH)
    float away = 0.0;
    vec3 d = normalize(view_ray((floor(gl_FragCoord.xy) * 2.0 + gather.zw + 0.5) / gather.xy));
    vec3 light = cloud_layer(c, d, normalize(sun_dir), sun_light, sky_light, 1.0 - smoothstep(-0.16, -0.05, c.star.y), jitter, int(cloud_more.w), clear, away);
    out_color = vec4(max(light, vec3(0.0)), clear);
    out_vel = vec4(away * 0.001 * (1.0 - clear), 0.0, 0.0, 0.0);
#else
    vec3 d = dome_direction(gl_FragCoord.xy / cloud_more.z);
    #if defined(OPEN)
        vec3 sky = cloud_open_sky(c, d, normalize(sun_dir), sun_light, sky_light, clear);
    #else
        vec3 sky = cloud_sky(c, d, normalize(sun_dir), sun_light, sky_light, jitter, int(cloud_more.w), clear);
    #endif
    out_color = vec4(max(sky, vec3(0.0)), clear);
#endif
}

#endif
