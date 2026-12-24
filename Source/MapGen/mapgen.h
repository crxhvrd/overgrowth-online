// Overgrowth Online map generator (docs_mapgen_plan.md, docs_mapgen_design.md). Plain C++17, no engine.
// The same seed and settings must give the same map on every PC: whole numbers wherever something is
// decided, Random below for every choice, no rand, std::shuffle, unordered containers or threads' order.
//
// map_layout.cpp   the fight: where is what, how high, the starts        make_layout
// map_check.cpp    is it fair, closed and walkable; a score              check_layout
// map_terrain.cpp  the land round it, textures' pictures                 write_terrain
// map_level.cpp    the level file and its objects                        write_level
// generated_arena  the game's side: a new map for every match, none kept
// Tools/mapgen     the same without the game: make maps, check hundreds
#pragma once
#include "steady_math.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace mapgen {

// World: x and z in whole centimetres from the middle, y up, 0 = the arena's floor.
// The arena's grid: one point a metre, from -kHalf to +kHalf, x first: index = (z + kHalf) * kSide + (x + kHalf)
constexpr int kHalf = 64, kSide = 2 * kHalf + 1;
inline int at(int x_m, int z_m) { return (z_m + kHalf) * kSide + (x_m + kHalf); }

struct Settings {
    uint64_t seed = 1;
    int attempt = 0;   // 0..7: the next try when a map is rejected
    int fighters = 8;  // 2..8, how many it is sized for
    int sides = 0;     // 0 free for all, 2..4 teams
    bool duel = false; // the ladder: two at a time
    enum Theme : uint8_t { kField, kQuarry } theme = kField;  // the abandoned field (field.h), or the first one: rocks and blocks between banks
};

// PCG32. One stream per purpose (Random(s, kStreamPaths)), so a change in one step leaves the others' rolls alone
enum Stream : uint32_t { kStreamShape = 1, kStreamPaths, kStreamHeights, kStreamCover, kStreamStarts, kStreamLand, kStreamDress, kStreamColour, kStreamLook, kStreamPlaces, kStreamSand };
class Random {
public:
    Random(const Settings& s, uint32_t stream);
    uint32_t next();
    int range(int lo, int hi);  // both ends included, even
    bool chance(int percent);
private:
    uint64_t state_, inc_;
};

enum Ground : uint8_t { kOutside = 0, kOpen, kPath, kPad, kRamp, kLedge };  // kLedge: a step too steep to walk, between two levels

struct Solid {              // something hard to hide behind, stand on or go round
    enum Kind : uint8_t { kRock, kWall, kPlatform, kProp } kind;  // a platform has a flat top to climb on
    int x, y, z;            // the middle of its foot
    int yaw_deg;            // 0..359, about y; 0: its width along x
    int half_w, half_d, height;  // of the box round it
};

struct Field;
struct Start { int x, y, z; int yaw_deg; };  // looking at the middle

struct Layout {
    Settings settings;
    int radius = 0;                  // of the arena, cm
    std::vector<int32_t> height;     // kSide * kSide, cm, every point (outside too: carry the edge on)
    std::vector<uint8_t> ground;     // kSide * kSide, Ground
    std::vector<int32_t> rim;        // 72 points, the border every 5 degrees: distance from the middle, cm
    std::vector<Solid> solids;
    std::vector<Start> starts;       // 8 to 12, any two >= 1150 cm apart if at all possible
    std::vector<Start> inner;        // (a field:) more of them anywhere on it, nearer each other: online_arena.as draws from all
    Start duel[2];                   // a fair pair 15 to 17 m apart, always there
    int centre_x = 0, centre_y = 0, centre_z = 0;  // where the sword in the middle lies
    std::string shape;               // which template, for the report
    std::shared_ptr<const Field> field;  // (a field: everything else about it; null: a quarry)
};

struct Report {
    bool ok = false;
    int score = 0;                   // 0..100
    std::vector<std::string> problems;  // why it was rejected, plain words with numbers
};

Layout make_layout(const Settings& s);
Report check_layout(const Layout& l);
// The first attempt that passes (its settings have the attempt), or the best of eight with report.ok == false
Layout make_checked(Settings s, Report* report);

bool write_terrain(const Layout& l, const std::string& folder, const std::string& name);
bool write_level(const Layout& l, const std::string& folder, const std::string& name, const std::string& title);
uint64_t digest(const Layout& l);    // FNV-1a over everything that matters for the fight

}  // namespace mapgen
