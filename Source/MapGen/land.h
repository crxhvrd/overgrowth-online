// Standalone landscape generator. All distances in metres, y up. One sample per metre.
#pragma once
#include "mapgen.h"
#include <algorithm>
#include <cmath>

namespace land {
using mapgen::Random;
using std::max;
using std::min;
using std::vector;
constexpr int N = 1024, H = N / 2, end = 346, wall = 374;
constexpr float Dry = 1000;  // Cell::bank where the land has no open water at all
inline int at(int x, int z) { return (511 - z) * N + x + H; }
inline int grid(float f) { return int(f + 512.5f) - 512; }
inline float sq(float a) { return a * a; }
inline float len(float x, float z) { return std::sqrt(x * x + z * z); }
inline float sat(float t) { return min(1.f, max(0.f, t)); }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth(float a, float b, float x) {
    float t = sat((x - a) / (b - a));
    return t * t * (3 - 2 * t);
}
inline float roll(Random& r, float a = 0, float b = 1) { return mix(a, b, (r.next() >> 8) * (1.f / 16777216)); }
float noise(float x, float z, float size, unsigned key);
struct Point {
    float x, y, z;
};
struct Clearing {
    Point centre;
    float radius;
};
struct Landmark {
    const char* name;
    Point site;
};
struct Ford {
    int at;      // path sample in the middle of the water
    float half;  // wet half-width along the path
};
struct Route {
    vector<Point> path;  // any direction, samples about 1 m apart (.7 to 1.5 in plan), front() is where the player starts
    bool loop = false;   // the last sample comes back beside the first
    vector<Clearing> clearings;
    vector<Ford> fords;        // where the path goes through water (none is fine)
    int high = 0, edge = 0;    // sample indices: the best view, the forest's edge
    float length = 0, maxSlope = 0;
};
struct Brook {
    vector<Point> bed;  // surveyed from the mouth uphill, y is the water line
    vector<float> half;
    struct Step {
        float x, y, z, half, along;
    };
    vector<Step> line;  // the same course smooth, every half metre: the one thing bed, banks and water are made from
    int wet = 0, pool = -1;
    float width(int i) const { return half[i]; }
};
struct Cell {
    float y = 0, runoff = 0, slope = 0, forest = 0, stone = 0, wet = 0;
    float low = 0;      // level of the low ground in this part of the map; "how high up" is y - low
    float water = -90;  // surface level of the nearest open water (river, lake, pool, sea)
    float bank = Dry;   // signed distance to that water's edge, below 0 in it
    float trail = 0, opening = 0;  // distance to path / clearing
    int step = 0;  // the nearest sample of route.path
    float rock = 0;  // estimated height of exposed rock above this sample
    float wear = 0;  // earth exposed by traffic
    float brook = 100, bar = 0;  // signed distance to brook edge, inside of bend (+) or cut bank (-)
    float drift = 0;  // sand the wind has laid down there, away from the water: dunes behind a beach, the floor of a dry canyon
    bool blocked = false, ledge = false, reserved = false, trunk = false;
};
enum Kind { Tree,
            Shrub,
            Stone,
            Crag,
            Kinds };
struct Object {
    Kind kind;
    int model;
    Point foot;
    float scale, radius, height, qy, qw, tint;
    bool distant;
    float sx = 1, sz = 1;  // rock scales along local depth and strike, scale is vertical
    bool mirrored = false;
};
enum Layer { Grass,
             Tall,
             Bloom,
             Seed,
             Ferns,
             Gravel,
             Litter,
             Yellow,
             White,
             Pink,
             Brush,
             Tufts,
             Herbs,
             Leaves,
             Bushes,
             Weeds,
             Sprigs,
             Blades,
             Cattails,
             Layers };
static_assert(Layers <= 19);
struct Model;
enum Support { Soil,
               Tread,
               Span,
               Mounted };
struct Prop {
    const Model* mesh;
    Point centre, scale;
    float qx, qy, qz, qw, tint, radius;
    Support support;
    Point local(float x, float y, float z) const;
};
// What grows on the land, its season and its light: chosen apart from its form (land_look.cpp)
struct Look {
    const char *wood = "", *hour = "";
    float beach = .5f, reeds = .3f, shoreRocks = 1;  // 0 to 1
    float fir = 0, pine = .32f, dead = 0, old = .24f;  // firs against broadleaves (-1 none, 1 all), pines among them, dead ones, big ones
    bool rims = false;  // rocks no higher than the edge they face
    float thick = 0, flowers = 1, ferns = 1, dry = 0;  // more or less wood, flowers, ferns; dry straw in the meadows
    Point meadow = {1, 1, 1}, leaf = {1, 1, 1}, needle = {1, 1, 1};
    const char* sky = "BlueClouds.tga";
    float season = 1.4f;  // the time of year (Source/Weather/season.h)
    float sunX = .48f, sunY = .72f, sunZ = .5012f, sunTint = 322.925f, fog = .86f;
};
struct Land {
    uint64_t seed;
    bool baked = false;
    unsigned key;
    int form;         // index into forms[]
    float open = .5;  // 0 closed forest ... 1 open country, as suits the form
    float dip;        // bedding angle about world Z
    bool sea = false; // the water at the map's edge goes on to the horizon
    float sand = 0;   // its shores: 0 pebbles and mud, 1 broad beaches of sand
    float blown = 0;  // sand the wind has carried off them, or into a canyon: 0 none
    bool structures = false;  // what somebody built: wonders, ruins, farms, camps, graves (off: nature alone)
    Look look;
    Route route;
    vector<int> sinks;  // cells the land drains into besides open water (a swallow hole, a gap at the map's edge)
    vector<Brook> brooks;
    vector<int> course;  // per cell: which step of which brook is nearest (brook << 16 | step), -1 far from all
    // Near a brook: the distance to its water's edge (below 0 in it) and the height its bed or bank has there
    bool stream(float x, float z, float* edge, float* bed) const;
    vector<Landmark> landmarks;
    vector<Cell> cells;
    vector<Object> objects;
    vector<Prop> props;
    vector<uint8_t> colour, weight, masks[Layers];
    const Cell& cell(int x, int z) const { return cells[at(x, z)]; }
    float height(float x, float z) const;
    float sandy(int x, int z) const;  // how much of that is sand here, by the water (0 away from it), or blown there
    float shoreSand(int x, int z) const;
    float tussock(int x, int z) const { return noise(float(x), float(z), 4.6f, key + 120) + .4f * noise(float(x), float(z), 11, key + 121); }  // (where grass holds the sand it heaps up)
    // The ground as the game draws it, far fewer triangles (land_ground.cpp); there once settle() has run
    vector<float> meshVerts, surface;
    vector<int> meshFaces;
    float ground(float x, float z) const;
    vector<float> rough;  // what uneven() put on each cell; planned(): the land without it
    float planned(float x, float z) const;
};
struct Model {
    const char* file;
    float width, height;
    int tris;
    float dx = 0, dz = 0;
    float depth = 0;                   // local X, width along Z
    float contactX = 0, contactZ = 0;  // lowest mesh vertex in box coordinates
};
inline Point Prop::local(float x, float y, float z) const {
    x *= mesh->depth * scale.x;
    y *= mesh->height * scale.y;
    z *= mesh->width * scale.z;
    float u = 2 * (qy * z - qz * y), v = 2 * (qz * x - qx * z), w = 2 * (qx * y - qy * x);
    return {centre.x + x + qw * u + qy * w - qz * v, centre.y + y + qw * v + qz * u - qx * w,
            centre.z + z + qw * w + qx * v - qy * u};
}
struct Part {
    const char* file;
    Point centre, tint;
    int nearDist, farDist, tris;
};
struct Species {
    float height, crown, trunk;
    float root, wide;  // where its foot is widest: how high above its lowest point, how far out (under that it draws in again: to be buried)
    vector<Part> parts;
};
extern const Species trees[];
extern const int TreeSpecies;
extern const Model models[];
extern const char* const forms[];
extern const int Forms;
Land terrain(uint64_t seed, int form = -1);  // form -1: the seed chooses
void dress(Land& l);  // its look
void populate(Land& l);
void places(Land& l);  // the wonder and the ruins, huts and gateways (land_places.cpp); before anything grows
void uneven(Land& l);  // (land_uneven.cpp)
void settle(Land& l);
void check(Land& l, bool talk = true);
void output(const Land& l, const std::string& folder, bool quiet = false);
void view(const Land& l, const std::string& file);
}  // namespace land
