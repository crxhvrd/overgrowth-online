//-----------------------------------------------------------------------------
//           Name: clouds.h
//      Developer: Overgrowth Online (crxhvrd)
//    Description: A live sky with volumetric clouds for the generated landscapes (docs_weather_plan.md, stage 1).
//                 The clouds stand in the world, a kilometre and more up, and are marched from the camera every frame,
//                 wherever it is: a quarter of a small picture's pixels at a time, the rest from the frames before, each
//                 piece of cloud found where it was then (its distance, the wind and the camera's way are known). That is
//                 laid over the opaque scene, before the water, the rain and the particles.
//                 The open sky behind them, and the whole sky for the land's light, the haze and the ray tracing (the
//                 small cube map), are square maps (cloud_dome.glsl) drawn a tile a frame.
//                 Vulkan only; without it, or with "clouds" 0, the sky stays as it was baked.
//        License: Apache-2.0, like the rest of the engine (see LICENSE)
//-----------------------------------------------------------------------------
#pragma once

#include <Asset/Asset/texture.h>
#include <Math/vec2.h>
#include <Math/vec3.h>
#include <Weather/fronts.h>
#include <Weather/storm.h>

#include <memory>
#include <string>

class LiveSky {
   public:
    // What the sky is to be; the one shown goes there in kChange seconds
    struct Weather {
        float cover = 0.35f;     // the share of the sky with clouds
        float kind = 0.48f;      // 0 a flat layer .. 0.5 fair-weather heaps .. 1 thunderheads
        float base = 1300.0f;    // the clouds' foot, metres
        float dark = 0.0f;       // 1 heavy with rain
        float streaks = 0.5f;    // high ice clouds
        float wind = 9.0f;       // metres a second, at the clouds
        float brightness = 1.0f; // whose light the level's is: under 0.5 the moon's (the sun is then opposite)
    };

    static bool Wanted();  // (the setting, and Vulkan)

    void Start(const std::string& level_name, const vec3& level_sun);  // (toward its own sun)
    void Stop();
    bool Running() const { return running_; }
    float Passed() const { return passed_; }  // seconds of the game, at the last Update
    // "own", or "<cover> <kind> <base> <dark> <streaks> <wind> <brightness>"; "changing <brightness> [minutes]": by itself
    // (Weather/fronts.h), online with the host's minutes
    void SetWeather(const std::string& words);
    // Where the sun and the moon are (gameplay/moon.as, each frame): "<sun x y z> <moon x y z>". Not told: the level's own sun, or the moon
    // where the sun would be, full
    void SetSun(const std::string& words);
    // What that has come to, for gameplay/fronts.as ("": it isn't changing by itself)
    std::string FrontWords();

    // The clouds themselves over the scene drawn so far (the bound target), as the active camera has them: anywhere, in among
    // them and above them too. `tint`: the sky's. `alone`: the frame's only screen (the picture builds up over a few frames)
    void Draw(class Camera* camera, const vec3& tint, bool alone);
    // They can't be before anything of the scene: to be drawn right after the sky, with the scene over them (things with soft
    // edges are blended with what is behind). Else, up there, after the opaque scene
    bool Behind(const vec3& eye) const;
    // For the motion pass (taa #MOTION): those just drawn, to `unit` and the next; none: "clouds_on" 0
    static void BindMotion(int unit);

    // Once a frame, before the scene: a tile (all of them the first time). True when a map was finished
    bool Update(const vec3& eye, const vec3& sun, double time);
    // The sky's own drawing, the open sky behind the clouds: the maps to `unit` and the next, the uniforms of envobject.frag's LiveSky
    void Bind(int unit, const vec3& eye);
    // The sky as it is now, between its two maps, into the bound cube face
    void DrawCubeFace(const float* mvp, class Model& box);
    // The shadows of its clouds on the land, for the scene's shaders (ClusterInfo's last ones) and GI's rays; the map: ShadeMap()
    struct Shade {
        float mean = 1.0f;  // what is left of the sun far from the camera
        float shade[4] = {};  // how far the wind has moved them (x, z), 1 / the map's size, how strong (0: none)
        float at[4] = {};     // the sun's slope, the map's middle
    };
    static const Shade& Shadows() { return shadows_; }
    const TextureRef& ShadeMap() const { return shade_map_; }
    // For the lightning (Weather/storm.h)
    ::Weather::Skies Above() const;
    // How bright the land under it is, beside a clear day's (the cube map's own ground)
    float GroundLight() const;

   private:
    struct Map {
        TextureRef open, texture;  // the sky without its clouds, for the screen; with them, for the land's light
        vec2 drift;
        vec3 eye;
        float ground = 1.0f;  // GroundLight's
    };
    static Shade shadows_;
    // The camera at a frame's drawing (cloud_view.glsl)
    struct View {
        vec3 eye, right, up, forward;
        float wide = 1.0f, high = 1.0f, near_plane = 0.1f;  // (the projection's scales)
        vec2 drift;
    };
    // The clouds of a moment, all the shader has to know
    struct Moment {
        Weather between, from, to;
        float change = 1.0f, growth = 0.0f;
        vec2 drift;
        vec3 star, moon;  // toward the sun and the moon, under the horizon too
        bool sweeps = false;  // the change comes over the horizon ...
        float line = 0.0f;    // ... and is this far (Fronts::Now)
    };

    void Ease(float seconds);
    bool Follow(bool at_once);
    void Between(float k);
    Moment Now() const;
    static float Ground(const Moment& m);
    void Turn();
    void LoadNight();
    void DrawShade(const vec3& eye);
    void DrawTiles(int first, int count);
    void DrawQuad(int shader);
    void SetMoment(const Moment& m, const vec3& eye, float size, float steps);
    void SetViews() const;

    bool running_ = false, filled_ = false;
    float passed_ = 0.0f;
    int size_ = 0, tile_ = 0, turn_ = 0;
    int last_ = 0, now_ = 1, next_ = 2;  // maps_: shown before, shown, being drawn
    Map maps_[3];
    TextureRef volume_, noise_;
    std::string level_;
    Weather own_, want_;
    Weather from_, to_;         // the change under way ...
    float change_ = 1.0f;       // ... and how far it is: 1 done, all of the sky is to_
    Weather shown_;             // between the two
    Moment drawn_;              // the map's being drawn
    vec2 wind_dir_ = vec2(1.0f, 0.0f), drift_;
    float growth_ = 0.0f;
    // The weather that changes by itself: asked for, and shown (not until the sky is where the forecast is)
    mutable Fronts::Forecast forecast_;  // (it thinks further ahead as it is asked)
    uint32_t seed_ = 0;
    int season_ = -1;                // whose weather that is (-1: not told yet: summer's), and since which minute
    double since_ = 0.0;
    void NewSeason(int season, double since);
    bool changing_ = false, joined_ = false, sweeps_ = false;
    double minutes_ = 0.0;           // since the level began
    float line_ = 0.0f, age_ = 0.0f; // the front's; seconds this PC has shown the level
    vec2 drift_start_, drift_from_;  // the wind has carried them on from there
    float growth_from_ = 0.0f;
    vec3 star_ = vec3(0.0f, 1.0f, 0.0f);          // toward the sun, wherever it is
    vec3 moon_ = vec3(0.0f, -1.0f, 0.0f);
    vec3 told_star_, told_moon_;
    float told_ = 0.0f;       // seconds SetSun's holds
    bool by_moon_ = false;    // the clouds' shadows are the moon's
    vec3 pole_ = vec3(0.0f, -1.0f, 0.0f);  // the sky's north pole
    float MoonPower() const;  // 1: a full moon's light
    vec3 stars_[3] = {vec3(1.0f, 0.0f, 0.0f), vec3(0.0f, 1.0f, 0.0f), vec3(0.0f, 0.0f, 1.0f)};  // the galaxy's axes (Turn)
    struct NightMaps;
    std::shared_ptr<NightMaps> night_read_;       // being read from the disk
    TextureRef night_[3];                         // the Milky Way's light and colour, the bright stars (Data/GLSL/night_sky.glsl)
    bool night_asked_ = false;
    vec3 noon_ = vec3(0.0f, 0.0f, 1.0f);          // the level's own sun, level: where it is highest
    TextureRef shade_map_;
    int shade_part_ = -1;  // the next slice (-1: none of it is drawn yet)
    // Where the shadows are beside their clouds (DrawShade)
    bool shade_placed_ = false;
    vec2 shade_off_, shade_slope_;
    float shade_ground_ = 0.0f, shade_still_ = 0.0f, shade_gone_ = 0.0f;  // the land's height; seconds the sun stands still; 1: faded out
    float sun_held_ = 0.0f, star_turns_ = 0.0f;
    // The picture of the clouds: this frame's quarter of it and how far they are; all of it, this frame's and last frame's
    TextureRef part_, part_far_, whole_[2], whole_far_[2];
    int wide_ = 0, high_ = 0, whole_now_ = 0;
    unsigned int frame_ = 0;
    bool gathered_ = false, among_ = false;
    View view_, was_;
    double time_ = -1.0;
};
