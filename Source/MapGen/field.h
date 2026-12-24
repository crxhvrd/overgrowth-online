// The abandoned field (docs_mapgen_plan.md): an old farm's plots behind its fences, a dense forest all round, one
// thing in the middle to remember the map by. Built from the game's own pieces at their own size.
// field_plan.cpp: the plan, the starts and the check. field_level.cpp: the ground, the grass, the forest, the files.
#pragma once
#include "mapgen.h"

namespace mapgen {

struct FieldPoint { double x, z; };

struct FieldProp {                 // stands by the middle of its box, as every object does
    const char* file;              // under Data/Objects/; null: the one great tree, its foot here
    double x, y, z, qx, qy, qz, qw, scale, tint[3];
};

struct Field {
    Settings settings;
    uint64_t key = 0;              // of its noises
    std::vector<FieldPoint> corners;  // of the fence, metres
    std::vector<std::vector<FieldPoint>> paths;  // from a gate in the fence to the yard in the middle
    struct Terrace { double angle, at, drop; };  // where (cos, sin) * p passes `at` the ground steps down
    std::vector<Terrace> terraces;
    struct Round { double x, z, inner, outer, rise; };  // a mound, or a hollow below 0
    std::vector<Round> rounds;
    std::vector<FieldPoint> furrows;  // (old furrows lie there, a hand high: no bumps)
    struct Plot { double x, z, yaw, half_w, half_d, level; int what; };  // level ground. what: 1 furrows, 2 bare earth, 0 as it is
    std::vector<Plot> plots;
    std::vector<FieldProp> props;
    int centrepiece = 0, forest = 0, mood = 0, grown = 0;  // grown: 0..100, how far the forest has come back in

    double inside(double x, double z) const;        // metres to the fence, below 0 outside it
    double path(double x, double z) const;          // metres to the nearest path's middle
    double raw(double x, double z) const;           // the land before the level plots
    double height(double x, double z) const;        // metres
    double ground(double x, double z) const;        // the same on the triangles that are drawn: one a metre near the field
    const Plot* plot(double x, double z, double margin) const;
};
constexpr int kFieldFine = 72;     // metres from the middle to where the ground goes over to 8 m triangles

double field_noise(uint64_t key, double x, double z, double cell);  // -1..1
Layout make_field(const Settings& s);
Report check_field(const Layout& l);
bool write_field(const Layout& l, const std::string& folder, const std::string& name, const std::string& title);

}  // namespace mapgen
