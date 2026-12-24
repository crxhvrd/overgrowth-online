// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
#include "storm.h"
#include "air.h"
#include "fogbank.h"
#include "many.h"

#include <Asset/Asset/soundgroup.h>
#include <Graphics/camera.h>
#include <Graphics/graphics.h>
#include <Graphics/shaders.h>
#include <Graphics/sky.h>
#include <Graphics/textures.h>
#include <Internal/config.h>
#include <Internal/profiler.h>
#include <Logging/logdata.h>
#include <Main/engine.h>
#include <Main/scenegraph.h>
#include <Math/vec2math.h>
#include <Math/vec3math.h>
#include <Physics/bulletworld.h>
#include <Sound/sound.h>

#include <algorithm>
#include <cmath>
#include <string>

extern Config config;

namespace {

using Weather::Aloft;
using Weather::Skies;

const double kTurn = 4.5;      // seconds; in each of them it strikes once, or not
const float kLasts = 1.1f;     // of them, a strike and its afterglow
const float kNearest = 600.0f, kFarthest = 7500.0f;  // from the map's middle, metres
const float kSound = 340.0f;

struct Strike {
    int64_t turn = -1;
    double at = 0.0;       // the clock's
    vec3 place;            // in the cloud
    float power = 1.0f;
    bool bolt = false;     // down to the ground, to be seen
    int strokes = 1;
    float when[5], strong[5];
};

struct Thunder {
    float in;    // seconds
    float away;   // metres
};

struct State {
    Aloft up;
    std::vector<Strike> now;
    std::vector<Thunder> thunder;
    int64_t last = -1;     // the last turn that was heard of
    double clock = -1.0;
    float foot = 1000.0f;
    float fog = 0.0f, said = 0.0f, rained = 0.0f, bow = 0.0f;
    bool looked = false, begun = false;
    float low = 0.0f, thins = 20.0f;   // the low ground's height; how far up the fog thins to a third
    int64_t drawn = -1;                // the bolt in `data`
    std::vector<float> data;
} g;

float Smooth(float from, float to, float x) {
    const float t = std::max(0.0f, std::min(1.0f, (x - from) / (to - from)));
    return t * t * (3.0f - 2.0f * t);
}

struct Dice {
    uint32_t h;
    Dice(uint32_t seed, uint64_t turn) : h(seed ^ (uint32_t)(turn * 0x9E3779B1u) ^ (uint32_t)(turn >> 32) * 0x85EBCA77u) { Next(); Next(); }
    float Next() {
        h += 0x6D2B79F5u;
        uint32_t t = (h ^ (h >> 15)) * (h | 1u);
        t ^= t + (t ^ (t >> 7)) * (t | 61u);
        return (float)((t ^ (t >> 14)) >> 8) / 16777216.0f;
    }
    float Pick(float from, float to) { return from + (to - from) * Next(); }
};

// The strike of a turn, if there is one
bool At(const Skies& skies, int64_t turn, Strike* s) {
    Dice dice(skies.seed, (uint64_t)turn);
    if (dice.Next() > 0.62f) {
        return false;
    }
    s->turn = turn;
    s->at = (double)turn * kTurn + dice.Pick(0.0f, (float)kTurn - kLasts);
    const float way = dice.Pick(0.0f, 6.2832f), away = kNearest + (kFarthest - kNearest) * std::pow(dice.Next(), 1.35f);
    s->bolt = dice.Next() < 0.38f;
    s->place = vec3(std::cos(way) * away, skies.foot + (s->bolt ? dice.Pick(150.0f, 500.0f) : dice.Pick(350.0f, 1900.0f)), std::sin(way) * away);
    s->power = dice.Pick(0.55f, 1.0f);
    s->strokes = 2 + (int)(dice.Next() * 3.99f);
    float when = 0.0f;
    for (int i = 0; i < s->strokes; ++i) {
        s->when[i] = when;
        s->strong[i] = i == 0 ? 1.0f : dice.Pick(0.35f, 0.95f);
        when += dice.Pick(0.045f, 0.16f);
    }
    return !skies.storm || skies.storm(vec2(s->place[0], s->place[2])) > 0.6f;
}

// How bright it is `t` seconds on. `soft`: as the land has it, without the hard flicker
float Shine(const Strike& s, float t, bool soft) {
    if (t < 0.0f || t > kLasts) {
        return 0.0f;
    }
    float sum = 0.10f * std::exp(-t / 0.22f);
    for (int i = 0; i < s.strokes; ++i) {
        const float since = t - s.when[i];
        if (since >= 0.0f) {
            sum += s.strong[i] * (soft ? 0.65f * std::exp(-since / 0.13f) * std::min(1.0f, since / 0.02f + 0.3f) : std::exp(-since / 0.055f));
        }
    }
    return s.power * std::min(sum, 1.3f) * Smooth(kLasts, kLasts * 0.7f, t);
}

float SinceIts(const Strike& s) { return (float)(g.clock - s.at); }

// How high the low ground is and how much the land rises from it: a coarse look at the map, once
void LookAtLand(SceneGraph* scenegraph) {
    std::vector<float> heights;
    for (int z = 0; z < 16; ++z) {
        for (int x = 0; x < 16; ++x) {
            const vec3 from((x - 7.5f) * 58.0f, 1500.0f, (z - 7.5f) * 58.0f);
            vec3 hit;
            if (scenegraph->bullet_world_->CheckRayCollision(from, from - vec3(0.0f, 2500.0f, 0.0f), &hit) != NULL) {
                heights.push_back(hit[1]);
            }
        }
    }
    g.looked = true;
    if (heights.size() < 16) {
        return;
    }
    std::sort(heights.begin(), heights.end());
    g.low = heights[heights.size() / 8];
    g.thins = std::max(5.0f, std::min(26.0f, (heights[heights.size() * 7 / 10] - g.low) * 0.45f));
}

void Play(float away) {
    // (a crack nearby, a long roll far off)
    const std::string path = away < 1500.0f ? "Data/Sounds/weather/thunder_strike_mike_koenig.xml" : "Data/Sounds/weather/tapio/thunder.xml";
    SoundGroupRef group = Engine::Instance()->GetAssetManager()->LoadSync<SoundGroup>(path);
    if (!group.valid()) {
        return;
    }
    SoundGroupPlayInfo info(*group, vec3(0.0f));
    info.flags = info.flags | SoundFlags::kRelative;
    info.gain = std::max(0.10f, 1.0f - 0.9f * std::pow(std::min(1.0f, away / 8000.0f), 0.6f));
    const int handle = Engine::Instance()->GetSound()->CreateHandle(__FUNCTION__);
    Engine::Instance()->GetSound()->PlayGroup(handle, info);
}

// A way down in ever smaller crooks, and what branches off it: rows of two ends, how wide, how bright
void Crooked(Dice& dice, const vec3& from, const vec3& to, int halvings, float wide, float bright, int branches, std::vector<float>* rows) {
    std::vector<vec3> way = {from, to};
    float off = distance(from, to) * 0.13f;
    for (int i = 0; i < halvings; ++i) {
        std::vector<vec3> finer;
        for (size_t k = 0; k + 1 < way.size(); ++k) {
            finer.push_back(way[k]);
            finer.push_back((way[k] + way[k + 1]) * 0.5f + vec3(dice.Pick(-off, off), dice.Pick(-off, off) * 0.35f, dice.Pick(-off, off)));
        }
        finer.push_back(way.back());
        way.swap(finer);
        off *= 0.54f;
    }
    for (size_t k = 0; k + 1 < way.size(); ++k) {
        const float left = branches > 0 ? 1.0f : 1.0f - 0.85f * (float)k / (float)way.size();  // (a branch dies away)
        for (float x : {way[k][0], way[k][1], way[k][2], wide * (0.5f + 0.5f * left), way[k + 1][0], way[k + 1][1], way[k + 1][2], bright * left}) {
            rows->push_back(x);
        }
    }
    for (int i = 0; i < branches; ++i) {
        const vec3& start = way[(size_t)(way.size() * dice.Pick(0.15f, 0.75f))];
        const float turn = dice.Pick(0.0f, 6.2832f), length = distance(from, to) * dice.Pick(0.16f, 0.42f);
        const vec3 end = start + vec3(std::cos(turn) * length * 0.75f, -length * dice.Pick(0.45f, 0.9f), std::sin(turn) * length * 0.75f);
        Crooked(dice, start, end, halvings - 2, wide * 0.45f, bright * 0.38f, 0, rows);
    }
}

}  // namespace

namespace Weather {

const Aloft& Up() { return g.up; }

void ClearStorm() {    ClearFog();
 g = State(); }

void SayFog(float fog) { g.said = std::max(0.0f, std::min(1.0f, fog)); }

void UpdateStorm(SceneGraph* scenegraph, const vec3& eye, float seconds, const Skies& skies) {
    if (scenegraph->bullet_world_ == NULL) {
        return;
    }
    PROFILER_ZONE(g_profiler_ctx, "Storm");
    if (!g.looked) {
        LookAtLand(scenegraph);
    }
    const Air& air = Now();
    g.foot = skies.foot;

    // The lightning. (A clock that was moved, by the host or a menu: only what strikes from here on)
    const int64_t turn = (int64_t)std::floor(skies.clock / kTurn);
    if (g.clock < 0.0 || std::fabs(skies.clock - g.clock) > 5.0) {
        g.now.clear();
        g.last = turn;
    }
    g.clock = skies.clock;
    for (int64_t t = std::max(g.last + 1, turn - 1); t <= turn; ++t) {
        Strike s;
        if (At(skies, t, &s)) {
            g.now.push_back(s);
            const float away = distance(eye, vec3(s.place[0], s.bolt ? g.low : s.place[1], s.place[2]));
            g.thunder.push_back({(float)(s.at - g.clock) + away / kSound, away});
        }
        g.last = t;
    }
    g.now.erase(std::remove_if(g.now.begin(), g.now.end(), [](const Strike& s) { return SinceIts(s) > kLasts; }), g.now.end());
    if (config.HasKey("weather_strike")) {  // (diagnostics: one bolt, that many seconds old for good; below 0: only in the cloud)
        const float old = config["weather_strike"].toNumber<float>();
        Strike s;
        s.turn = 7;
        s.bolt = old >= 0.0f;
        s.at = g.clock - std::fabs(old);
        s.place = vec3(1500.0f, g.foot + (s.bolt ? 250.0f : 900.0f), -900.0f);
        s.when[0] = 0.0f;
        s.strong[0] = 1.0f;
        g.now.assign(1, s);
    }
    for (size_t i = 0; i < g.thunder.size();) {
        g.thunder[i].in -= seconds;
        if (g.thunder[i].in <= 0.0f) {
            Play(g.thunder[i].away);
            g.thunder.erase(g.thunder.begin() + i);
        } else {
            ++i;
        }
    }

    // What the land gets of it: next to its own light, so that a night isn't turned into a day (nor a day into nothing but white)
    const float day = Smooth(-0.10f, 0.30f, skies.star[1]);
    vec3 toward(0.0f, 0.001f, 0.0f);
    float lit = 0.0f;
    for (const Strike& s : g.now) {
        const vec3 way = s.place - eye;
        const float away = length(way), much = Shine(s, SinceIts(s), true) / (1.0f + (away / 2200.0f) * (away / 2200.0f));
        toward += way * (much / std::max(away, 1.0f));
        lit += much;
    }
    if (config.HasKey("weather_flash")) {  // (diagnostics: held)
        lit = config["weather_flash"].toNumber<float>();
        toward = vec3(0.3f, 0.8f, 0.2f);
    }
    toward = normalize(toward);
    g.up.flash = vec4(toward[0], toward[1], toward[2], lit * (0.11f + 0.34f * day));

    // The fog: from what has rained into cool, still air; thinner every clear night until the sun is up
    const float cool = 1.0f - Smooth(0.05f, 0.45f, skies.star[1]), still = 1.0f - Smooth(3.2f, 6.5f, length(air.steady) * 10.0f);
    const float damp = air.wet * (1.0f - Smooth(0.15f, 0.5f, air.rain));
    float fog = std::max(still * std::max(damp * (0.30f + 0.60f * cool), 0.26f * cool), g.said);
    if (config.HasKey("weather_fog")) {
        fog = std::max(0.0f, std::min(1.0f, config["weather_fog"].toNumber<float>()));
        g.fog = fog;
    }
    g.fog = g.begun ? g.fog + (fog - g.fog) * (1.0f - std::exp(-seconds / 14.0f)) : fog;
    g.up.fog = vec4(g.fog > 0.01f ? g.fog * g.fog / 140.0f : 0.0f, g.low, 1.0f / g.thins, 1.0f);

    // The rainbow: drops still in the air, the sun back and low enough
    const vec3 c = scenegraph->primary_light.color * scenegraph->primary_light.intensity;
    const float sun = Smooth(0.30f, 0.90f, c[0] * 0.2126f + c[1] * 0.7152f + c[2] * 0.0722f) * Smooth(0.02f, 0.08f, skies.star[1]);
    g.rained = air.rain > 0.12f ? std::min(1.0f, g.rained + seconds / 12.0f) : std::max(0.0f, g.rained - seconds / 170.0f);
    float bow = Smooth(0.0f, 0.6f, g.rained) * sun * (1.0f - Smooth(0.55f, 0.66f, skies.star[1]));
    if (config.HasKey("weather_bow")) {
        g.bow = bow = config["weather_bow"].toNumber<float>();
    }
    g.bow += (bow - g.bow) * (1.0f - std::exp(-seconds / 8.0f));
    const float strong = scenegraph->primary_light.intensity * (1.0f + 1.4f * Smooth(0.25f, 0.90f, c[1]));
    const vec3 light = scenegraph->primary_light.color * strong;
    g.up.bow = vec4(light[0], light[1], light[2], g.bow > 0.01f ? g.bow * 0.040f : 0.0f);
    g.begun = true;
}

void SetFlashes(Shaders* shaders, const vec3& eye) {
    vec4 two[2] = {vec4(0.0f, 0.0f, 0.0f, 0.0f), vec4(0.0f, 0.0f, 0.0f, 0.0f)};
    for (const Strike& s : g.now) {
        const vec3 from = s.place - eye;
        const vec4 row(from[0], from[1], from[2], Shine(s, SinceIts(s), false) * std::exp(-length(from) * 0.00010f));
        if (row[3] > two[0][3]) {
            two[1] = two[0];
            two[0] = row;
        } else if (row[3] > two[1][3]) {
            two[1] = row;
        }
    }
    shaders->SetUniformVec4("flash_one", two[0]);
    shaders->SetUniformVec4("flash_two", two[1]);
}

void DrawAir(SceneGraph* scenegraph, Camera* camera) {
    if (g.up.fog[0] <= 0.0f && g.up.bow[3] <= 0.0f) {
        return;
    }
    PROFILER_GPU_ZONE(g_profiler_ctx, "Fog on the sky");
    static VertexLayout layout;
    static Quad quad;
    quad.Make(2, 2);
    if (layout.Count() == 0) {
        layout.Add("corner", 0, 2);
    }
    Graphics* graphics = Graphics::Instance();
    Shaders* shaders = Shaders::Instance();
    const bool covers = graphics->multisample_framebuffer_exists && graphics->use_sample_alpha_to_coverage;
    if (covers) {  // (alpha is how much one sees through it)
        graphics->setAlphaToCoverage(false);
    }
    GLState over;
    over.blend = true;
    over.cull_face = over.depth_test = over.depth_write = false;
    graphics->setGLState(over);
    graphics->SetBlendFunc(GL_ONE, GL_SRC_ALPHA, GL_ZERO, GL_ONE);
    const int shader = shaders->returnProgram("weather_sky");
    shaders->setProgram(shader);
    const mat4 back = invert(camera->GetViewMatrix()), plain = camera->GetUnjitteredProjMatrix();
    shaders->SetUniformVec3("eye", camera->GetPos());
    shaders->SetUniformVec3("view_right", normalize(back.GetRotatedvec3(vec3(1.0f, 0.0f, 0.0f))) / plain.entries[0]);
    shaders->SetUniformVec3("view_up", normalize(back.GetRotatedvec3(vec3(0.0f, 1.0f, 0.0f))) / plain.entries[5]);
    shaders->SetUniformVec3("view_forward", normalize(back.GetRotatedvec3(vec3(0.0f, 0.0f, -1.0f))));
    shaders->SetUniformVec2("size", vec2((float)graphics->scene_dims[0], (float)graphics->scene_dims[1]));
    shaders->SetUniformVec4("weather_fog", g.up.fog);
    shaders->SetUniformVec4("weather_volume", FogVolume());
    shaders->SetUniformVec4("weather_bow", g.up.bow);
    shaders->SetUniformVec4("weather_flash", g.up.flash);
    const Air& air = Now();
    shaders->SetUniformVec4("weather_wind", vec4(air.wind[0], air.wind[1], air.gone[0], air.gone[1]));
    shaders->SetUniformVec3("ws_light", scenegraph->primary_light.pos);
    Textures::Instance()->bindTexture(scenegraph->sky->GetSpecularCubeMapTexture(), 2);
    GLuint buffers[1] = {quad.corners.id()};
    GLintptr offsets[1] = {0};
    GLsizei strides[1] = {2 * (GLsizei)sizeof(GLfloat)};
    graphics->BeginVertexLayout(layout, shader, 1u, buffers, offsets, strides, quad.faces.id());
    graphics->DrawElements(GL_TRIANGLES, quad.count, GL_UNSIGNED_INT, 0);
    graphics->EndVertexLayout();
    graphics->ResetVertexAttribArrays();
    graphics->SetBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (covers) {
        graphics->setAlphaToCoverage(true);
    }
}

void DrawBolts(Camera* camera) {
    const Strike* best = NULL;
    float shine = 0.02f;
    for (const Strike& s : g.now) {
        const float now = s.bolt ? Shine(s, SinceIts(s), false) : 0.0f;
        if (now > shine) {
            shine = now;
            best = &s;
        }
    }
    if (best == NULL) {
        return;
    }
    PROFILER_GPU_ZONE(g_profiler_ctx, "Lightning");
    if (g.drawn != best->turn) {
        g.drawn = best->turn;
        g.data.clear();
        Dice dice(0x51F15EEDu, (uint64_t)best->turn);
        const vec3 top(best->place[0], g.foot + 170.0f, best->place[2]);
        const vec3 end(top[0] + dice.Pick(-260.0f, 260.0f), g.low - 15.0f, top[2] + dice.Pick(-260.0f, 260.0f));
        Crooked(dice, top, end, 6, 1.2f, 1.0f, 5, &g.data);
    }
    static VertexLayout layout;
    static Quad quad;
    quad.Make(2, 2);
    if (layout.Count() == 0) {
        layout.Add("corner", 0, 2);
        layout.Add("bolt_from", 1, 4);
        layout.Add("bolt_to", 1, 4, GL_FLOAT, GL_FALSE, 4 * sizeof(GLfloat));
        layout.SetDivisor(1, 1);
    }
    std::vector<float> rows = g.data;
    for (size_t i = 7; i < rows.size(); i += 8) {
        rows[i] *= shine * 9.0f;
    }
    Graphics* graphics = Graphics::Instance();
    Shaders* shaders = Shaders::Instance();
    GLState over;
    over.blend = over.depth_test = true;
    over.cull_face = over.depth_write = false;
    graphics->setGLState(over);
    graphics->SetBlendFunc(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
    const int shader = shaders->returnProgram("weather_sky #BOLT");
    shaders->setProgram(shader);
    shaders->SetUniformMat4("view_proj", camera->GetProjMatrix() * camera->GetViewMatrix());
    shaders->SetUniformVec3("eye", camera->GetPos());
    shaders->SetUniformFloat("pixel", 2.0f / (std::max(0.1f, camera->GetProjMatrix().entries[5]) * std::max(1, graphics->scene_dims[1])));
    shaders->SetUniformFloat("foot", g.foot);
    DrawMany(layout, quad, shader, rows, 8);
    graphics->SetBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

}  // namespace Weather
