//-----------------------------------------------------------------------------
//           Name: clouds.cpp
//      Developer: Overgrowth Online (crxhvrd)
//        License: Apache-2.0, like the rest of the engine (see LICENSE)
//-----------------------------------------------------------------------------
#include "clouds.h"

#include <Graphics/camera.h>
#include <Graphics/cloud_noise.h>
#include <Graphics/glstate.h>
#include <Graphics/graphics.h>
#include <Graphics/model.h>
#include <Graphics/render_backend.h>
#include <Graphics/shaders.h>
#include <Graphics/textures.h>
#include <Graphics/vbocontainer.h>

#include <Internal/config.h>
#include <Internal/filesystem.h>
#include <Internal/profiler.h>
#include <Weather/air.h>
#include <Logging/logdata.h>
#include <Math/vec2math.h>
#include <Math/vec3math.h>

#include <stb_image.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <thread>

namespace {

const int kAcross = 8;                  // tiles along a side
const int kTiles = kAcross * kAcross;
const float kChange = 30.0f;            // seconds from one weather to another
const int kLightSize = 1024;            // the map for the land's light
const char* kOpenShader = "clouds #TILE #OPEN";
const char* kTileShader = "clouds #TILE";
const char* kMarchShader = "clouds #MARCH";
const char* kGatherShader = "clouds #GATHER";
const char* kLayShader = "clouds #LAY";
const char* kCubeShader = "clouds #CUBE";
const char* kShadeShader = "clouds #SHADE";
const int kShadeSize = 512, kShadeParts = 8;  // the shadows' map, drawn a slice a frame
const float kShadeWide = 4096.0f;             // ... metres
const float kShadeLow = 0.25f;                // as low as the sun gets for their shapes (its sine: about 14 degrees)
const float kShadeDark = 0.86f;               // how much of the sun a thick cloud takes (a fight goes on under it)

int Quality() {
    return std::max(0, std::min(3, config.HasKey("clouds") ? config["clouds"].toNumber<int>() : 2));
}

float Smooth(float from, float to, float x) {
    x = std::max(0.0f, std::min(1.0f, (x - from) / (to - from)));
    return x * x * (3.0f - 2.0f * x);
}

// (but for the light: that follows the hour, not the weather)
bool SameClouds(const LiveSky::Weather& a, const LiveSky::Weather& b) {
    return a.cover == b.cover && a.kind == b.kind && a.base == b.base && a.dark == b.dark && a.streaks == b.streaks && a.wind == b.wind;
}

void Smooth(const TextureRef& t) {
    Textures* textures = Textures::Instance();
    textures->SetSamplingParameter(t, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    textures->SetSamplingParameter(t, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    textures->SetSamplingParameter(t, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    textures->SetSamplingParameter(t, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
}

// Which of the two lights the clouds: the sun until it is gone for them too, 2 km up, a little after sunset
vec3 Beam(const vec3& star, const vec3& moon) {
    return star[1] > -0.05f ? star : normalize(vec3(moon[0], std::max(moon[1], 0.03f), moon[2]));  // (SetMoment: a moon that is down gives none)
}

const LiveSky* g_motion = NULL;  // drawn this frame, for BindMotion

}  // namespace

LiveSky::Shade LiveSky::shadows_;

bool LiveSky::Wanted() {
    return UseVulkan() && Quality() > 0;
}

void LiveSky::Start(const std::string& level_name, const vec3& level_sun) {
    Textures* textures = Textures::Instance();
    LoadNight();
    if (!volume_.valid()) {
        const auto began = std::chrono::steady_clock::now();
        const int threads = std::max(1, std::min(8, (int)std::thread::hardware_concurrency() - 1));
        std::vector<uint8_t> volume = CloudNoise::MakeVolume(threads), weather = CloudNoise::MakeWeather(threads);
        volume_ = textures->make3DTexture(CloudNoise::kVolume, CloudNoise::kVolume, CloudNoise::kVolume, GL_RGBA8, GL_RGBA, true, &volume[0]);
        noise_ = textures->makeTexture(CloudNoise::kWeather, CloudNoise::kWeather, GL_RGBA8, GL_RGBA, true, &weather[0]);
        for (const TextureRef* t : {&volume_, &noise_}) {
            textures->SetSamplingParameter(*t, GL_TEXTURE_WRAP_S, GL_REPEAT);
            textures->SetSamplingParameter(*t, GL_TEXTURE_WRAP_T, GL_REPEAT);
            textures->SetSamplingParameter(*t, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            textures->SetSamplingParameter(*t, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        }
        textures->SetSamplingParameter(volume_, GL_TEXTURE_WRAP_R, GL_REPEAT);
        textures->SetTextureName(volume_, "Clouds::Volume");
        textures->SetTextureName(noise_, "Clouds::Weather");
        LOGI << "Clouds: noise made in " << std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - began).count() << " ms" << std::endl;
    }

    time_ = -1.0;
    filled_ = false;
    tile_ = 0;
    running_ = true;
    if (level_name == level_) {
        return;  // (its sky loaded again: the weather goes on)
    }
    level_ = level_name;
    shade_part_ = -1;
    shade_placed_ = false;
    noon_ = vec3(level_sun[0], 0.0f, level_sun[2]);
    noon_ = length(noon_) < 0.01f ? vec3(0.0f, 0.0f, 1.0f) : normalize(noon_);

    // The level's own weather, the same on every PC: mostly fair days, some with towers or a broken sky
    uint32_t seed = 0;
    for (char c : level_name) {
        seed = seed * 31 + (unsigned char)c;
    }
    auto pick = [&](int n, float from, float to) { return from + (to - from) * CloudNoise::Unit(CloudNoise::Hash(seed, (uint32_t)n, 5, 71)); };
    seed_ = seed;
    own_ = Weather();
    own_.cover = pick(1, 0.34f, 0.62f);
    own_.kind = pick(2, 0.40f, 0.66f);
    own_.base = pick(3, 1050.0f, 1500.0f);
    own_.streaks = pick(4, 0.0f, 0.8f);
    own_.wind = pick(5, 6.0f, 14.0f);
    const float turn = pick(6, 0.0f, 6.2831853f);
    wind_dir_ = vec2(std::cos(turn), std::sin(turn));
    drift_ = drift_start_ = vec2(pick(7, 0.0f, 40000.0f), pick(8, 0.0f, 40000.0f));
    growth_ = 0.0f;
    season_ = -1;
    since_ = 0.0;
    forecast_.Begin(seed, {own_.cover, own_.kind, own_.base, own_.dark, own_.streaks, own_.wind}, 1, 0.0);
    minutes_ = config.HasKey("weather_skip") ? config["weather_skip"].toNumber<float>() : 0.0;  // (diagnostics: from later on)
    changing_ = joined_ = sweeps_ = false;
    line_ = age_ = 0.0f;
    want_ = shown_ = from_ = to_ = own_;
    change_ = 1.0f;
}

void LiveSky::Stop() {
    if (running_) {
        Textures::Instance()->PinUnit(TEX_CLOUD_SHADE, false);
    }
    running_ = false;
    ::Weather::Clear();
    shadows_ = Shade();
    shade_map_.clear();
    shade_part_ = -1;
    for (Map& m : maps_) {
        m.texture.clear();
        m.open.clear();
    }
    for (TextureRef* t : {&part_, &part_far_, &whole_[0], &whole_[1], &whole_far_[0], &whole_far_[1]}) {
        t->clear();
    }
    size_ = wide_ = high_ = 0;
    if (g_motion == this) {
        g_motion = NULL;
    }
}

void LiveSky::SetWeather(const std::string& words) {
    if (words.compare(0, 9, "changing ") == 0) {
        float brightness = 1.0f, minutes = -1.0f, since = -1.0f;
        int season = -1;
        const int n = sscanf(words.c_str() + 9, "%f %f %d %f", &brightness, &minutes, &season, &since);
        changing_ = true;
        want_.brightness = brightness >= 0.0f && brightness <= 2.0f ? brightness : 1.0f;
        if (n >= 2 && minutes >= 0.0f && minutes < 1e5f && std::fabs(minutes - minutes_) > 1.0 / 60.0) {
            minutes_ = minutes;  // (a second apart is nothing at the clouds)
        }
        // (told by the host since when: every PC then thinks up the same weather; else from now on)
        if (n >= 3 && season >= 0 && season <= 3 && (season != season_ || (since >= 0.0f && std::fabs(since - since_) > 0.02))) {
            NewSeason(season, since >= 0.0f ? since : age_ < 5.0f && minutes_ < 1.0 ? 0.0 : minutes_);
        }
        return;
    }
    changing_ = joined_ = false;
    Weather w;
    if (sscanf(words.c_str(), "%f %f %f %f %f %f %f", &w.cover, &w.kind, &w.base, &w.dark, &w.streaks, &w.wind, &w.brightness) != 7) {
        w = own_;
        if (words.compare(0, 4, "own ") == 0) {  // ("own <brightness>": its clouds by night)
            w.brightness = (float)atof(words.c_str() + 4);
        }
    }
    auto in = [](float v, float from, float to) { return v >= from ? std::min(v, to) : from; };  // (not a number: `from`)
    w.cover = in(w.cover, 0.0f, 1.0f);
    w.kind = in(w.kind, 0.0f, 1.0f);
    w.base = in(w.base, 200.0f, 4000.0f);
    w.dark = in(w.dark, 0.0f, 1.0f);
    w.streaks = in(w.streaks, 0.0f, 1.0f);
    w.wind = in(w.wind, 0.0f, 60.0f);
    w.brightness = in(w.brightness, 0.0f, 2.0f);
    want_ = w;
}

void LiveSky::SetSun(const std::string& words) {
    vec3 sun, moon;
    if (sscanf(words.c_str(), "%f %f %f %f %f %f", &sun[0], &sun[1], &sun[2], &moon[0], &moon[1], &moon[2]) != 6) {
        return;
    }
    const float a = length(sun), b = length(moon);
    if (a > 0.5f && a < 2.0f && b > 0.5f && b < 2.0f) {
        told_star_ = sun / a;
        told_moon_ = moon / b;
        told_ = 0.5f;
    }
}

// (a half moon gives far less than half of it: moon.as has the same)
static float PhasePower(const vec3& star, const vec3& moon) {
    return std::pow(std::max(0.0f, std::min(1.0f, 0.5f - 0.5f * dot(star, moon))), 1.6f);
}

float LiveSky::MoonPower() const {
    return PhasePower(star_, moon_);
}

// Another season, another forecast. From the sky as it is they go over to it as from any other weather
void LiveSky::NewSeason(int season, double since) {
    season_ = season;
    since_ = std::floor(since * 100.0) / 100.0;
    forecast_.Begin(seed_, {own_.cover, own_.kind, own_.base, own_.dark, own_.streaks, own_.wind}, season, since_);
    joined_ = sweeps_ = false;
}

std::string LiveSky::FrontWords() {
    if (!changing_) {
        return std::string();
    }
    Fronts::Now n = forecast_.At(minutes_);
    if (!joined_) {  // (its clouds have yet to gather: no rain before them, and the light stays as it is until they are half there: -1)
        n.rain = 0.0f;
        n.sun = SameClouds(to_, want_) && change_ > 0.5f ? n.sun : -1.0f;
    }
    char words[160];
    snprintf(words, sizeof(words), "%.4f %.3f %d %.3f %.2f %.2f %d %d %.2f %.2f", minutes_, n.rain, n.storm ? 1 : 0, n.sun, wind_dir_[0] * n.wind, wind_dir_[1] * n.wind, (int)n.name, (int)n.next, n.next_in, since_);
    return words;
}

// The sky as the forecast has it. From another weather it first changes the usual way to what the forecast has (false until then)
bool LiveSky::Follow(bool at_once) {
    const Fronts::Now n = forecast_.At(minutes_);
    auto weather = [](const Fronts::Sky& s) {
        Weather w;
        w.cover = s.cover;
        w.kind = s.kind;
        w.base = s.base;
        w.dark = s.dark;
        w.streaks = s.streaks;
        w.wind = s.wind;
        return w;
    };
    const Weather from = weather(n.from), to = weather(n.to);
    const vec2 blown = wind_dir_ * (float)n.blown;
    if (!joined_) {
        const Weather& nearer = n.here < 0.5f ? from : to;
        if (!at_once && (change_ < 1.0f || !SameClouds(to_, nearer) || (n.change > 0.0f && n.change < 1.0f))) {
            const float brightness = want_.brightness;
            want_ = nearer;
            want_.brightness = brightness;
            return false;
        }
        joined_ = true;
        // (there from the start: where they are on every PC)
        drift_from_ = at_once ? drift_start_ : drift_ - blown;
        growth_from_ = at_once ? 0.0f : growth_ - (float)n.grown;
    }
    from_ = from;
    to_ = to;
    change_ = n.change;
    sweeps_ = n.sweeps && n.change < 1.0f;
    line_ = n.line;
    Between(n.here);
    drift_ = drift_from_ + blown;
    growth_ = growth_from_ + (float)n.grown;
    return true;
}

void LiveSky::Ease(float seconds) {
    if (change_ < 1.0f) {
        if (!sweeps_ && !SameClouds(want_, to_) && SameClouds(want_, from_)) {
            std::swap(from_, to_);  // (back again: from where it is)
            change_ = 1.0f - change_;
        }
        // (another weather yet: this change is hurried to its end first)
        change_ = std::min(1.0f, change_ + seconds / kChange * (SameClouds(want_, to_) ? 1.0f : 2.5f));
    }
    if (change_ >= 1.0f && !SameClouds(want_, to_)) {
        from_ = to_;
        to_ = want_;
        change_ = 0.0f;
    }
    // (a front left on its way goes on over the horizon)
    sweeps_ = sweeps_ && change_ > 0.0f && change_ < 1.0f;
    line_ = Fronts::Line(change_);
    Between(sweeps_ ? Fronts::Here(line_) : Smooth(0.0f, 1.0f, change_));
}

void LiveSky::Between(float k) {
    auto between = [k](float a, float b) { return a + (b - a) * k; };
    shown_.cover = between(from_.cover, to_.cover);
    shown_.kind = between(from_.kind, to_.kind);
    shown_.base = between(from_.base, to_.base);
    shown_.dark = between(from_.dark, to_.dark);
    shown_.streaks = between(from_.streaks, to_.streaks);
    shown_.wind = between(from_.wind, to_.wind);
}

bool LiveSky::Update(const vec3& eye, const vec3& sun, double time) {
    if (!running_) {
        return false;
    }
    PROFILER_GPU_ZONE(g_profiler_ctx, "Clouds");
    Textures* textures = Textures::Instance();
    static const int kSizes[4] = {1024, 1024, 2048, 2048};
    const int size = kSizes[Quality()];
    if (size != size_) {
        size_ = size;
        for (Map& m : maps_) {
            m.open = textures->makeRectangularTexture(size, size, GL_RGBA16F, GL_RGBA);
            m.texture = textures->makeRectangularTexture(kLightSize, kLightSize, GL_RGBA16F, GL_RGBA);
            for (const TextureRef* t : {&m.open, &m.texture}) {
                Smooth(*t);
            }
            textures->SetTextureName(m.open, "Clouds::Open sky");
            textures->SetTextureName(m.texture, "Clouds::Sky");
        }
        filled_ = false;
    }

    const float passed = time_ < 0.0 ? 0.0f : (float)std::max(0.0, std::min(0.25, time - time_));
    time_ = time;
    if (!filled_) {
        shown_ = from_ = to_ = want_;  // (nothing seen yet: at once)
        change_ = 1.0f;
    }
    if (config["clouds_hold"].toNumber<int>() == 3) {  // (diagnostics: how evenly they go on, beside the wall clock)
        static std::chrono::steady_clock::time_point last;
        static int frames = 0, still = 0;
        static float off = 0.0f, all = 0.0f;
        const auto now = std::chrono::steady_clock::now();
        const float wall = std::chrono::duration<float>(now - last).count();
        last = now;
        if (wall < 0.25f) {
            off += std::fabs(passed - wall);
            all += wall;
            still += passed <= 0.0f ? 1 : 0;
            if (++frames == 500) {
                LOGI << "Clouds: a frame's way off by " << off / all * 100.0f << "% on average, " << still << " of 500 frames without any" << std::endl;
                frames = still = 0;
                off = all = 0.0f;
            }
        }
    }
    minutes_ += passed / 60.0;
    // (a player who comes later has the others' sky at once, behind the loading screen)
    if (!changing_ || !Follow(!filled_ || age_ < 5.0f)) {
        Ease(passed);
        drift_ += wind_dir_ * (shown_.wind * passed);
        growth_ += passed * (0.8f + 2.2f * shown_.kind);
    }
    age_ += passed;
    passed_ = passed;
    ::Weather::Update(passed, wind_dir_ * shown_.wind, changing_ ? minutes_ : -1.0, [this](double minutes) { return forecast_.At(minutes).rain; });

    // (a flash of lightning swings the light about for a moment: the clouds aren't lit from there. The hour itself never jumps,
    // weather.as)
    const bool told = told_ > 0.0f;
    told_ -= passed;
    const vec3 star = told ? told_star_ : normalize(want_.brightness < 0.5f ? sun * -1.0f : sun);
    if (!told && filled_ && dot(star, star_) < 0.98f && sun_held_ < 0.8f) {
        sun_held_ += std::max(passed, 0.001f);
    } else {
        // (degrees a frame, evened out)
        const float turned = std::acos(std::max(-1.0f, std::min(1.0f, dot(star, star_)))) * 57.29578f;
        star_turns_ += ((filled_ && turned < 12.0f ? turned : 0.0f) - star_turns_) * 0.1f;
        star_ = star;
        moon_ = told ? told_moon_ : star * -1.0f;
        Turn();
        sun_held_ = 0.0f;
    }
    if (!night_[2].valid()) {
        LoadNight();
    }
    DrawShade(eye);

    const bool first = !filled_;
    if (first || tile_ == 0) {
        // (the whole map is of this moment)
        drawn_ = Now();
        Map& m = maps_[next_];
        m.drift = drift_;
        m.eye = vec3(eye[0], 2.0f, eye[2]);  // (from the ground: the land has the light of this one)
        m.ground = Ground(drawn_);
        ++turn_;
        tile_ = 0;
    }
    // (maps more often while the weather changes or the sun hurries, about one a degree: smaller steps from one to the next)
    const int hurry = std::max(change_ < 1.0f ? 2 : 1, std::min(4, (int)std::ceil((float)kTiles * star_turns_)));
    const int count = first ? kTiles : std::min(kTiles - tile_, hurry);
    DrawTiles(tile_, count);
    tile_ += count;
    if (tile_ < kTiles) {
        return false;
    }
    tile_ = 0;
    last_ = first ? next_ : now_;
    now_ = next_;
    filled_ = true;
    // (the one that isn't seen. It was "the last one's": with one map for both to begin with, one of the three was never used
    // again, and the tiles went into a map on the screen: squares in a sky that changed fast, user 12-23)
    next_ = 0;
    while (next_ == now_ || next_ == last_) {
        ++next_;
    }
    return true;
}

// The whole night sky goes round one pole with the hour, as from the Earth: the sun's arc at the equinox (weather.as,
// WeatherArc: 45 degrees up at noon) is the sky's equator from 45 degrees south; the sun stands off it by the time of year, the moon
// by its age (moon.as)
void LiveSky::Turn() {
    const float kNoon = 0.7854f;
    const vec3 up(0.0f, 1.0f, 0.0f), side = normalize(cross(up, noon_)), high = noon_ * std::cos(kNoon) + up * std::sin(kNoon);
    const vec3 north = noon_ * std::sin(kNoon) - up * std::cos(kNoon);  // the sky's north pole (under the horizon; the south one: 45 degrees up)
    // (0 h of right ascension: across from the sun, on that arc)
    const float along = std::atan2(-dot(star_, high), dot(star_, side));
    const vec3 zero = side * -std::cos(along) + high * std::sin(along), six = cross(north, zero);
    static const float kGalaxy[3][3] = {{-0.0548755604f, -0.8734370902f, -0.4838350155f}, {0.4941094279f, -0.4448296300f, 0.7469822445f}, {-0.8676661490f, -0.1980763734f, 0.4559837762f}};
    for (int i = 0; i < 3; ++i) {
        pole_ = north;
        stars_[i] = zero * kGalaxy[i][0] + six * kGalaxy[i][1] + north * kGalaxy[i][2];
    }
}

struct LiveSky::NightMaps {
    struct Image {
        stbi_uc* data = NULL;
        int w = 0, h = 0;
    } image[3];
    std::atomic<bool> done{false};
    ~NightMaps() {
        for (Image& i : image) {
            if (i.data != NULL) {
                stbi_image_free(i.data);
            }
        }
    }
};

// The night's three pictures, read beside the game (0.3 s), then made into textures
void LiveSky::LoadNight() {
    static const char* names[3] = {"Data/Textures/OvergrowthOnline/night_glow.png", "Data/Textures/OvergrowthOnline/night_tone.png", "Data/Textures/OvergrowthOnline/night_stars.png"};
    if (!night_asked_) {
        night_asked_ = true;
        std::string paths[3];
        for (int i = 0; i < 3; ++i) {
            char abs_path[kPathSize];
            if (FindFilePath(names[i], abs_path, kPathSize, kDataPaths | kModPaths, false) == -1) {
                LOGW << "Night sky: no " << names[i] << ": a night without stars" << std::endl;
                return;
            }
            paths[i] = abs_path;
        }
        auto maps = std::make_shared<NightMaps>();
        night_read_ = maps;
        std::thread([maps, paths]() {
            for (int i = 0; i < 3; ++i) {
                // (stb_image's own settings are others' to change: files read whole, no turning over)
                int n = 0;
                maps->image[i].data = stbi_load(paths[i].c_str(), &maps->image[i].w, &maps->image[i].h, &n, i == 0 ? 1 : 4);
            }
            maps->done = true;
        }).detach();
        return;
    }
    if (night_read_ == NULL || !night_read_->done) {
        return;
    }
    const std::shared_ptr<NightMaps> maps = night_read_;
    night_read_.reset();
    for (const NightMaps::Image& i : maps->image) {
        if (i.data == NULL) {
            LOGW << "Night sky: a picture couldn't be read: a night without stars" << std::endl;
            return;
        }
    }
    Textures* textures = Textures::Instance();
    for (int i = 0; i < 3; ++i) {
        const NightMaps::Image& image = maps->image[i];
        night_[i] = textures->makeTexture(image.w, image.h, i == 0 ? GL_R8 : GL_RGBA8, i == 0 ? GL_RED : GL_RGBA, i != 2, image.data);
        textures->SetSamplingParameter(night_[i], GL_TEXTURE_WRAP_S, GL_REPEAT);
        textures->SetSamplingParameter(night_[i], GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        textures->SetSamplingParameter(night_[i], GL_TEXTURE_MIN_FILTER, i != 2 ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST);
        textures->SetSamplingParameter(night_[i], GL_TEXTURE_MAG_FILTER, i != 2 ? GL_LINEAR : GL_NEAREST);
        textures->SetTextureName(night_[i], "Night sky");
    }
}

LiveSky::Moment LiveSky::Now() const {
    Moment m;
    m.between = shown_;
    m.from = from_;
    m.to = to_;
    m.change = change_;
    m.growth = growth_;
    m.drift = drift_;
    m.star = star_;
    m.moon = moon_;
    m.sweeps = sweeps_;
    m.line = line_;
    return m;
}

// The clouds' shadows: a map that goes with the wind and repeats, so a place in it is always the same piece of cloud, and only
// what the clouds turn into is drawn anew
void LiveSky::DrawShade(const vec3& eye) {
    PROFILER_GPU_ZONE(g_profiler_ctx, "Shade");
    Graphics* graphics = Graphics::Instance();
    Shaders* shaders = Shaders::Instance();
    Textures* textures = Textures::Instance();
    if (!shade_map_.valid()) {
        shade_map_ = textures->makeRectangularTexture(kShadeSize, kShadeSize, GL_R16F, GL_RED);
        textures->SetSamplingParameter(shade_map_, GL_TEXTURE_WRAP_S, GL_REPEAT);
        textures->SetSamplingParameter(shade_map_, GL_TEXTURE_WRAP_T, GL_REPEAT);
        textures->SetSamplingParameter(shade_map_, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        textures->SetSamplingParameter(shade_map_, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        textures->SetTextureName(shade_map_, "Clouds::Shade");
        shade_part_ = -1;
    }
    // (whichever is over the land)
    const bool by_moon = star_[1] < 0.0f, changes = by_moon != by_moon_;
    by_moon_ = by_moon;
    vec3 sun = by_moon ? moon_ : star_;
    const float up = sun[1];
    sun[1] = std::max(up, kShadeLow);
    const vec2 slope(sun[0] / sun[1], sun[2] / sun[1]);
    // The clouds are more than a kilometre up: from there the turning sun would sweep their shadows over the land, twenty metres a
    // second at 30 degrees and two hundred at 10 (user 12-23). So a shadow keeps its cloud: it goes with the wind, and the sun only
    // slants it, about its own middle. Where they belong is found anew when the sun has stood still for a while, or is on the horizon
    const float body = shown_.base + 250.0f;
    const bool dark = up < 0.01f || changes;
    if (!shade_placed_) {
        shade_ground_ = eye[1];
    }
    const vec2 belongs = slope * (body - shade_ground_);
    const float moved = length(slope - shade_slope_);
    shade_slope_ = slope;
    shade_still_ = moved > 1e-6f ? 0.0f : shade_still_ + passed_;
    if (!shade_placed_) {
        shade_off_ = belongs;
        shade_gone_ = 0.0f;
        shade_placed_ = true;
        shade_part_ = -1;
    } else if (dark) {
        shade_off_ = belongs;
    }
    // (they fade out where they are and in where they belong)
    const bool away = shade_still_ > 1.5f && length(shade_off_ - belongs) > 40.0f;
    const bool fades = away || shade_gone_ > 0.0f;
    shade_gone_ = std::max(0.0f, std::min(1.0f, shade_gone_ + (away ? 1.0f : -1.0f) * passed_ / 2.0f));
    if (away && shade_gone_ >= 1.0f) {
        shade_off_ = belongs;
    }
    // (heights count from the ground here: the slant doesn't move the land's own part either)
    const vec2 start = drift_ - slope * shade_ground_;
    const vec2 middle = vec2(eye[0], eye[2]) - slope * eye[1] - start;
    const Moment now = Now();
    GLState state;
    state.blend = false;
    state.cull_face = false;
    state.depth_test = false;
    state.depth_write = false;
    graphics->setGLState(state);
    graphics->PushViewport();
    graphics->PushRenderTarget();
    graphics->BindRenderTarget(shade_map_);
    const bool all = shade_part_ < 0 || fades;
    const int high = all ? kShadeSize : kShadeSize / kShadeParts;
    graphics->setViewport(0, all ? 0 : shade_part_ * high, kShadeSize, (all ? 0 : shade_part_ * high) + high);
    const int shader = shaders->returnProgram(kShadeShader);
    shaders->setProgram(shader);
    shaders->SetUniformVec3("sun_dir", sun);
    shaders->SetUniformVec4("shade_map", vec4(middle[0], middle[1], kShadeWide / (float)kShadeSize, kShadeWide));
    // (a low sun comes through many clouds: no single shadows then, the same mean light everywhere)
    const float mean = 1.0f - 0.8f * shown_.cover, low = 1.0f - Smooth(0.04f, 0.22f, up);
    const vec2 off = shade_off_ - slope * body;
    shaders->SetUniformVec4("shade_from", vec4(off[0], off[1], mean, std::max(Smooth(0.0f, 1.0f, shade_gone_), low * 0.85f)));
    SetMoment(now, eye, 0.0f, 0.0f);
    DrawQuad(shader);
    graphics->PopRenderTarget();
    graphics->PopViewport();
    shade_part_ = all ? 0 : (shade_part_ + 1) % kShadeParts;

    // (a closed sky has no single shadows: the level's sunlight is less then, weather.as)
    const float closed = Smooth(0.72f, 1.0f, shown_.cover);
    shadows_.shade[0] = start[0];
    shadows_.shade[1] = start[1];
    shadows_.shade[2] = 1.0f / kShadeWide;
    shadows_.shade[3] = config["clouds_shadows"].toNumber<bool>() || !config.HasKey("clouds_shadows") ? kShadeDark * (1.0f - closed) : 0.0f;
    shadows_.at[0] = slope[0];
    shadows_.at[1] = slope[1];
    shadows_.at[2] = middle[0];
    shadows_.at[3] = middle[1];
    shadows_.mean = mean;
    textures->bindTexture(shade_map_, TEX_CLOUD_SHADE);
    textures->PinUnit(TEX_CLOUD_SHADE, true);
}

void LiveSky::DrawQuad(int shader) {
    Graphics* graphics = Graphics::Instance();
    static VBOContainer verts, indices;
    static VertexLayout layout;
    if (layout.Count() == 0) {
        layout.Add("vert_attrib", 0, 2);
        const GLfloat corners[] = {0, 0, 1, 0, 1, 1, 0, 1};
        const GLuint faces[] = {0, 1, 2, 0, 2, 3};
        verts.Fill(kVBOFloat | kVBOStatic, sizeof(corners), (void*)corners);
        indices.Fill(kVBOElement | kVBOStatic, sizeof(faces), (void*)faces);
    }
    GLuint buffers[1] = {verts.id()};
    GLintptr offsets[1] = {0};
    GLsizei strides[1] = {2 * sizeof(GLfloat)};
    graphics->BeginVertexLayout(layout, shader, 1u, buffers, offsets, strides, indices.id());
    graphics->DrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
    graphics->EndVertexLayout();
}

void LiveSky::SetMoment(const Moment& m, const vec3& eye, float size, float steps) {
    Shaders* shaders = Shaders::Instance();
    const Weather& w = m.between;
    // (the eyes open a little as the light goes: a night stays dark; the moon's sky comes up with the moon)
    const float moon = config.HasKey("clouds_moon") ? config["clouds_moon"].toNumber<float>() : 0.015f;  // (diagnostics)
    const float up = m.star[1];
    shaders->SetUniformVec3("star", m.star);
    const float night = 1.0f - Smooth(-0.15f, 0.02f, up), by_moon = moon * night * PhasePower(m.star, m.moon);
    shaders->SetUniformVec3("moon", m.moon);
    shaders->SetUniformVec4("star_power", vec4(up > -0.32f ? std::exp(2.7f * (1.0f - Smooth(-0.17f, 0.03f, up))) : 0.0f, m.moon[1] > -0.12f ? by_moon : 0.0f, night, by_moon * Smooth(0.0f, 0.10f, m.moon[1])));
    shaders->SetUniformVec3("eye", eye);
    // (the two overlap: the sky doesn't clear in between)
    const bool changing = m.change < 1.0f;
    const Weather &a = changing ? m.from : m.to, &b = m.to;
    shaders->SetUniformVec4("cloud_one", vec4(a.cover, a.kind, a.base, changing && !m.sweeps ? Smooth(0.1f, 1.0f, m.change) : 0.0f));
    shaders->SetUniformVec4("cloud_other", vec4(b.cover, b.kind, b.base, changing ? (m.sweeps ? 0.0f : 1.0f - Smooth(0.0f, 0.9f, m.change)) : 1.0f));
    // (a front: how far each is gone depends on the place, weather_front.glsl)
    const bool front = changing && m.sweeps;
    shaders->SetUniformVec4("cloud_front", front ? vec4(wind_dir_[0], wind_dir_[1], m.line, 1.0f / Fronts::kWide) : vec4(0.0f));
    shaders->SetUniformVec2("cloud_darks", vec2(a.dark, b.dark));
    shaders->SetUniformVec4("cloud_shape", vec4(w.cover, w.kind, w.base, w.dark));
    shaders->SetUniformVec4("cloud_wind", vec4(m.drift[0], m.drift[1], wind_dir_[0], wind_dir_[1]));
    shaders->SetUniformVec4("cloud_more", vec4(w.streaks, m.growth, size, steps));
    Textures::Instance()->bindTexture(volume_, 0);
    Textures::Instance()->bindTexture(noise_, 1);
}

static GLState PlainState() {
    GLState state;
    state.blend = false;
    state.cull_face = false;
    state.depth_test = false;
    state.depth_write = false;
    return state;
}

void LiveSky::DrawTiles(int first, int count) {
    Graphics* graphics = Graphics::Instance();
    Shaders* shaders = Shaders::Instance();
    graphics->setGLState(PlainState());
    graphics->PushViewport();
    graphics->PushRenderTarget();
    const Map& m = maps_[next_];
    for (int with = 0; with < 2; ++with) {
        const int size = with ? kLightSize : size_, side = size / kAcross;
        graphics->BindRenderTarget(with ? m.texture : m.open);
        const int shader = shaders->returnProgram(with ? kTileShader : kOpenShader);
        shaders->setProgram(shader);
        shaders->SetUniformVec3("sun_dir", Beam(drawn_.star, drawn_.moon));
        shaders->SetUniformFloat("turn", (float)(turn_ & 63));
        SetMoment(drawn_, m.eye, (float)size, 44.0f);
        for (int i = first; i < first + count; ++i) {
            // (scattered over the map, not row by row: 37 and 64 share no factor)
            const int at = i * 37 % kTiles;
            graphics->setViewport(at % kAcross * side, at / kAcross * side, at % kAcross * side + side, at / kAcross * side + side);
            DrawQuad(shader);
        }
    }
    graphics->PopRenderTarget();
    graphics->PopViewport();
}

void LiveSky::SetViews() const {
    Shaders* shaders = Shaders::Instance();
    shaders->SetUniformVec3("view_right", view_.right / view_.wide);
    shaders->SetUniformVec3("view_up", view_.up / view_.high);
    shaders->SetUniformVec3("view_forward", view_.forward);
    shaders->SetUniformVec3("was_right", was_.right * was_.wide);
    shaders->SetUniformVec3("was_up", was_.up * was_.high);
    shaders->SetUniformVec3("was_forward", was_.forward);
    const vec2 blown = view_.drift - was_.drift;
    shaders->SetUniformVec3("view_moved", view_.eye - was_.eye - vec3(blown[0], 0.0f, blown[1]));
    shaders->SetUniformFloat("view_near", view_.near_plane);
}

bool LiveSky::Behind(const vec3& eye) const {
    // (a landscape's hills are far lower than any cloud's foot)
    return eye[1] < std::min(from_.base, to_.base) - 150.0f;
}

void LiveSky::Draw(Camera* camera, const vec3& tint, bool alone) {
    g_motion = NULL;
    if (!running_ || !filled_) {
        return;
    }
    PROFILER_GPU_ZONE(g_profiler_ctx, "Draw clouds");
    Graphics* graphics = Graphics::Instance();
    Shaders* shaders = Shaders::Instance();
    Textures* textures = Textures::Instance();
    static const float kPart[4] = {0.5f, 0.5f, 0.7f, 1.0f};
    static const float kSteps[4] = {40.0f, 40.0f, 60.0f, 90.0f};
    const int width = graphics->scene_dims[0], height = graphics->scene_dims[1];
    const int part_wide = std::max(16, (int)std::ceil(width * kPart[Quality()] * 0.5f)), part_high = std::max(16, (int)std::ceil(height * kPart[Quality()] * 0.5f));
    if (part_wide * 2 != wide_ || part_high * 2 != high_) {
        wide_ = part_wide * 2;
        high_ = part_high * 2;
        part_ = textures->makeRectangularTexture(part_wide, part_high, GL_RGBA16F, GL_RGBA);
        part_far_ = textures->makeRectangularTexture(part_wide, part_high, GL_R16F, GL_RED);
        for (int i = 0; i < 2; ++i) {
            whole_[i] = textures->makeRectangularTexture(wide_, high_, GL_RGBA16F, GL_RGBA);
            whole_far_[i] = textures->makeRectangularTexture(wide_, high_, GL_R16F, GL_RED);
        }
        for (const TextureRef* t : {&part_, &part_far_, &whole_[0], &whole_[1], &whole_far_[0], &whole_far_[1]}) {
            Smooth(*t);
            textures->SetTextureName(*t, "Clouds::Picture");
        }
        gathered_ = false;
    }

    const mat4 proj = camera->GetProjMatrix(), plain = camera->GetUnjitteredProjMatrix(), back = invert(camera->GetViewMatrix());
    was_ = view_;
    view_.eye = back.GetTranslationPart();
    view_.right = normalize(back.GetRotatedvec3(vec3(1.0f, 0.0f, 0.0f)));
    view_.up = normalize(back.GetRotatedvec3(vec3(0.0f, 1.0f, 0.0f)));
    view_.forward = normalize(back.GetRotatedvec3(vec3(0.0f, 0.0f, -1.0f)));
    view_.wide = plain.entries[0];
    view_.high = plain.entries[5];
    view_.near_plane = plain.entries[14];
    view_.drift = drift_;
    const bool go_on = gathered_ && alone && distance(view_.eye, was_.eye) < 200.0f && dot(view_.forward, was_.forward) > 0.7f;
    if (!go_on) {
        was_ = view_;
    }
    ++frame_;
    static const int kOrder[4][2] = {{0, 0}, {1, 1}, {1, 0}, {0, 1}};
    const vec4 gather((float)wide_, (float)high_, (float)kOrder[frame_ & 3][0], (float)kOrder[frame_ & 3][1]);

    const bool samples = graphics->multisample_framebuffer_exists;
    among_ = !Behind(view_.eye);
    if (samples && among_) {  // (as the water has it)
        graphics->PushRenderTarget();
        graphics->BlitDepthBuffer();
        graphics->PopRenderTarget();
    }
    graphics->setGLState(PlainState());
    graphics->PushViewport();
    graphics->PushRenderTarget();
    {
        PROFILER_GPU_ZONE(g_profiler_ctx, "March");
        graphics->BindRenderTarget(RenderTarget().Color(part_).Color(part_far_));
        graphics->setViewport(0, 0, part_wide, part_high);
        const int shader = shaders->returnProgram(kMarchShader);
        shaders->setProgram(shader);
        const Moment now = Now();
        shaders->SetUniformVec3("sun_dir", Beam(star_, moon_));
        shaders->SetUniformFloat("turn", (float)(frame_ & 63));
        shaders->SetUniformVec4("gather", gather);
        SetViews();
        SetMoment(now, view_.eye, 0.0f, kSteps[Quality()]);
        DrawQuad(shader);
    }
    {
        PROFILER_GPU_ZONE(g_profiler_ctx, "Gather");
        const int last = whole_now_;
        whole_now_ ^= 1;
        graphics->BindRenderTarget(RenderTarget().Color(whole_[whole_now_]).Color(whole_far_[whole_now_]));
        graphics->setViewport(0, 0, wide_, high_);
        const int shader = shaders->returnProgram(kGatherShader);
        shaders->setProgram(shader);
        shaders->SetUniformVec4("gather", gather);
        shaders->SetUniformFloat("gathered", go_on ? 1.0f : 0.0f);
        SetViews();
        textures->bindTexture(part_, 0);
        textures->bindTexture(part_far_, 1);
        textures->bindTexture(whole_[last], 2);
        DrawQuad(shader);
        gathered_ = alone;
    }
    graphics->PopRenderTarget();
    graphics->PopViewport();
    {
        PROFILER_GPU_ZONE(g_profiler_ctx, "Lay");
        if (samples && graphics->use_sample_alpha_to_coverage) {
            graphics->setAlphaToCoverage(false);  // (alpha is what is seen through them)
        }
        GLState over = PlainState();
        over.blend = true;
        graphics->setGLState(over);
        graphics->SetBlendFunc(GL_ONE, GL_SRC_ALPHA, GL_ZERO, GL_ONE);
        const int shader = shaders->returnProgram(kLayShader);
        shaders->setProgram(shader);
        shaders->SetUniformVec3("tint", tint);
        // (what the frame's jitter adds to a place in the picture)
        shaders->SetUniformVec4("lay", vec4((float)width, (float)height, (plain.entries[8] - proj.entries[8]) * 0.5f, (plain.entries[9] - proj.entries[9]) * 0.5f));
        SetViews();
        shaders->SetUniformVec3("star", star_);
        shaders->SetUniformInt("among", among_ ? 1 : 0);
        ::Weather::SetFlashes(shaders, view_.eye);
        shaders->SetUniformFloat("flash_day", Smooth(-0.10f, 0.30f, star_[1]));
        textures->bindTexture(whole_[whole_now_], 0);
        textures->bindTexture(whole_far_[whole_now_], 1);
        textures->bindTexture(graphics->screen_depth_tex, 2);
        DrawQuad(shader);
        graphics->SetBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        if (samples && graphics->use_sample_alpha_to_coverage) {
            graphics->setAlphaToCoverage(true);
        }
    }
    g_motion = go_on ? this : NULL;
}

void LiveSky::BindMotion(int unit) {
    Textures* textures = Textures::Instance();
    const LiveSky* sky = g_motion;
    g_motion = NULL;
    Shaders::Instance()->SetUniformInt("clouds_on", sky != NULL ? 1 : 0);
    if (sky == NULL) {
        textures->bindBlankTexture(unit);
        textures->bindBlankTexture(unit + 1);
        return;
    }
    sky->SetViews();
    Shaders* shaders = Shaders::Instance();
    shaders->SetUniformInt("among", sky->among_ ? 1 : 0);
    // (the stars in step with their sky; a jump of the clock isn't a movement)
    static vec3 last[3];
    const vec3* now = sky->stars_;
    const float same = std::min(dot(last[0], now[0]), dot(last[2], now[2]));
    const bool turns = same > 0.9995f && sky->star_[1] < -0.06f;
    shaders->SetUniformInt("stars_turn", turns ? 1 : 0);
    if (turns) {
        static const char* rows[3] = {"stars_was_x", "stars_was_y", "stars_was_z"};
        for (int i = 0; i < 3; ++i) {
            shaders->SetUniformVec3(rows[i], now[0] * last[0][i] + now[1] * last[1][i] + now[2] * last[2][i]);
        }
    }
    std::copy(now, now + 3, last);
    textures->bindTexture(sky->whole_[sky->whole_now_], unit);
    textures->bindTexture(sky->whole_far_[sky->whole_now_], unit + 1);
}

void LiveSky::Bind(int unit, const vec3& eye) {
    Shaders* shaders = Shaders::Instance();
    Textures* textures = Textures::Instance();
    const bool on = running_ && filled_;
    shaders->SetUniformInt("live_sky", on ? 1 : 0);
    if (!on) {
        textures->bindBlankTexture(unit);
        textures->bindBlankTexture(unit + 1);
        return;
    }
    const Map* shown[2] = {&maps_[last_], &maps_[now_]};
    static const char* names[2] = {"live_last", "live_now"};
    for (int i = 0; i < 2; ++i) {
        const Map& m = *shown[i];
        textures->bindTexture(m.open, unit + i);
        // (the high ice alone moves in there: 8 km up, in a faster wind, clouds.glsl)
        const vec2 blown = (drift_ - m.drift) * 1.6f;
        shaders->SetUniformVec4(names[i], vec4(blown[0] - (eye[0] - m.eye[0]), -(eye[1] - m.eye[1]), blown[1] - (eye[2] - m.eye[2]), std::max(8000.0f - eye[1], 300.0f)));
    }
    shaders->SetUniformFloat("live_blend", (float)tile_ / (float)kTiles);
    shaders->SetUniformVec4("live_star", vec4(star_, 1.0f - Smooth(-0.22f, -0.06f, star_[1])));
    shaders->SetUniformVec4("live_moon", vec4(moon_, MoonPower()));
    shaders->SetUniformVec3("live_pole", pole_);
    shaders->SetUniformVec3("stars_x", stars_[0]);
    shaders->SetUniformVec3("stars_y", stars_[1]);
    shaders->SetUniformVec3("stars_z", stars_[2]);
    shaders->SetUniformInt("night_maps", night_[2].valid() ? 1 : 0);
    if (night_[2].valid()) {
        for (int i = 0; i < 3; ++i) {
            textures->bindTexture(night_[i], TEX_NIGHT_SKY + i);
        }
    }
}

void LiveSky::DrawCubeFace(const float* mvp, Model& box) {
    Graphics* graphics = Graphics::Instance();
    Shaders* shaders = Shaders::Instance();
    if (!box.VBO_vertices.valid()) {
        box.createVBO();
    }
    const int shader = shaders->returnProgram(kCubeShader);
    shaders->setProgram(shader);
    shaders->SetUniformMat4("mvp_mat", mvp);
    // (between the two as the screen has them)
    Textures::Instance()->bindTexture(maps_[last_].texture, 0);
    Textures::Instance()->bindTexture(maps_[now_].texture, 1);
    shaders->SetUniformFloat("live_blend", (float)tile_ / (float)kTiles);
    static VertexLayout layout;
    if (layout.Count() == 0) {
        layout.Add("vert_coord", 0, 3);
    }
    VBOContainer* vbos[1] = {&box.VBO_vertices};
    graphics->BeginVertexLayout(layout, shader, vbos, box.VBO_faces.id());
    graphics->DrawElements(GL_TRIANGLES, box.faces.size(), GL_UNSIGNED_INT, 0);
    graphics->EndVertexLayout();
    graphics->ResetVertexAttribArrays();
}

::Weather::Skies LiveSky::Above() const {
    ::Weather::Skies s;
    s.seed = seed_;
    s.star = star_;
    s.foot = shown_.base;
    s.clock = age_;
    if (!changing_) {
        const ::Weather::Air& air = ::Weather::Now();
        const float storm = air.storm && air.rain > 0.25f ? 1.0f : 0.0f;
        s.storm = [storm](const vec2&) { return storm; };
        return s;
    }
    const Fronts::Now n = forecast_.At(minutes_);
    s.clock = minutes_ * 60.0;
    s.foot = n.storm_to ? n.to.base : n.storm_from ? n.from.base : shown_.base;
    const float from = joined_ && n.storm_from ? 1.0f : 0.0f, to = joined_ && n.storm_to ? 1.0f : 0.0f;
    if (n.sweeps && n.change < 1.0f) {  // (it flashes beyond the hills before the storm is here, and when it has gone)
        const vec2 way = wind_dir_;
        const float line = n.line;
        s.storm = [from, to, way, line](const vec2& at) {
            const float come = std::max(0.0f, std::min(1.0f, (line - (at[0] * way[0] + at[1] * way[1])) / Fronts::kWide + 0.5f));
            return from + (to - from) * come;
        };
    } else {
        const float now = from + (to - from) * n.here;
        s.storm = [now](const vec2&) { return now; };
    }
    return s;
}

float LiveSky::GroundLight() const {
    const float k = (float)tile_ / (float)kTiles;
    return maps_[last_].ground * (1.0f - k) + maps_[now_].ground * k;
}

float LiveSky::Ground(const Moment& m) {
    const float closed = std::max(0.0f, std::min(1.0f, (m.between.cover - 0.45f) / 0.5f));
    // (in step with SetMoment's: the sun on the land, then the dusk's sky, then the moon)
    const float up = m.star[1], light = std::max(0.008f, Smooth(-0.12f, 0.40f, up));
    return light * (1.0f - closed * (0.45f + 0.30f * m.between.dark));
}
