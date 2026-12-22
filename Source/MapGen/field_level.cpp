// The abandoned field's files: its pictures and the ground itself, the grass layers, the forest, the level.
#include "field.h"
#include "land.h"
#include "map_png.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <thread>

namespace mapgen {

static const double kPi = 3.14159265358979323846;
static const int N = 1024;

static std::string fmt(const char* f, ...) {
    char b[1024];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    return b;
}
static double smooth(double a, double b, double v) {
    const double t = std::max(0.0, std::min(1.0, (v - a) / (b - a)));
    return t * t * (3 - 2 * t);
}

template <class F>
static void rows(F&& f) {
    std::vector<std::thread> threads;
    const int n = (int)std::max(1u, std::min(16u, std::thread::hardware_concurrency()));
    for (int t = 0; t < n; ++t)
        threads.emplace_back([&, t] { for (int row = t; row < N; row += n) f(row); });
    for (auto& t : threads) t.join();
}

// The layers that grow on it (land_level.cpp's plants, as dense as a field grown wild wants them)
struct Layer {
    const char *name, *file;
    double density, lo, hi, conform;
    int distance;
    double tint;
};
static const Layer kLayers[] = {
    {"grass", "Forest/turf.xml", 2.5, .55, 1.05, .8, 28, .6},
    {"tall", "Forest/tall_turf.xml", 1.6, .7, 1.2, .6, 30, .6},
    {"seed", "Plants/Groundcover/GrassSeed.xml", .6, .4, .72, .3, 30, .5},
    {"white", "Forest/flower_white.xml", 2.6, .5, .95, .32, 28, 0},
    {"yellow", "Forest/flower_yellow.xml", 2.4, .5, .95, .32, 28, 0},
    {"brush", "Forest/wisps.xml", 1.9, .65, 1.3, .5, 30, .65},
    {"ferns", "Plants/Trees/temperate/low_fern_.xml", 1.3, .28, .62, .5, 30, .5},
    {"herbs", "Forest/creeper.xml", 1.5, .6, 1.25, 1, 26, .5},
    {"litter", "Plants/Trees/temperate/dead_bough.xml", .26, .08, .36, 1, 28, .3},
    {"straw", "Forest/straw.xml", 1.6, .6, 1.15, .6, 30, .8},
    {"leaves", "Forest/fallen_leaves.xml", 2.8, .7, 1.2, 1, 13, 0},
    {"bushes", "Plants/Groundcover/HoneySuckle.xml", .7, .35, .8, .3, 34, .5},
    {"sprigs", "Forest/sprig.xml", 3.6, .4, .9, .6, 18, .6}};  // (small tufts: they close the turf and fray its edges)
static const int kLayerCount = sizeof(kLayers) / sizeof(kLayers[0]);

// The time of year: what it does to the meadow's ground, the leaves, the needles
struct Season {
    const char* name;
    int odds;
    double meadow[3], leaf[3], needle[3], dry, flowers, fallen;  // dry: straw all over; fallen: leaves lying out on the field
};
static const Season kSeasons[] = {
    {"spring", 20, {.93, 1.05, .88}, {1.06, 1.1, .84}, {1, 1.02, .96}, -.25, 1.5, 0},
    {"early summer", 30, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}, 0, 1, 0},
    {"late summer", 24, {1.14, 1.03, .95}, {1.08, .99, .82}, {1.03, 1, .93}, .55, .5, .05},
    {"autumn", 26, {1.2, 1.01, .86}, {1.74, .98, .41}, {1, .98, .9}, .35, .15, .6}};
static const Season& season(const Field& f) {
    Random rng(f.settings, kStreamPlaces);
    int k = 0;
    for (int n = rng.range(0, 99); k < 3 && n >= kSeasons[k].odds; ++k) n -= kSeasons[k].odds;
    return kSeasons[k];
}

// What a metre of it is: 0..1 each
struct Spot {
    double y, slope, in, earth, leaves, rock, dry, mask[kLayerCount];
};

static Spot look(const Field& f, const Season& year, double x, double z) {
    Spot s{};
    s.y = f.height(x, z);
    const double dx = (f.height(x + 1, z) - f.height(x - 1, z)) / 2, dz = (f.height(x, z + 1) - f.height(x, z - 1)) / 2;
    s.slope = std::sqrt(dx * dx + dz * dz);
    s.in = f.inside(x, z);
    const double big = field_noise(f.key + 10, x, z, 17), mid = field_noise(f.key + 11, x, z, 6), fine = field_noise(f.key + 12, x, z, 2.3);
    const double path = f.path(x, z), yard = std::sqrt(x * x + z * z);
    s.earth = smooth(1.9 + .5 * fine, .7 + .3 * fine, path) * (.75 + .25 * mid);
    s.earth = std::max(s.earth, .75 * smooth(5.2 + fine, 2.4, yard));
    const Field::Plot* plot = f.plot(x, z, .3);
    const bool furrows = plot && plot->what == 1;
    if (plot && plot->what == 2) s.earth = std::max(s.earth, .8 + .2 * mid);
    if (furrows) s.earth = 1;
    if (f.centrepiece == 3) s.earth = std::max(s.earth, .9 * smooth(9 + 1.5 * mid, 5.5, yard));
    for (const auto& t : f.terraces) {  // (the bank between two levels: grass worn through to earth and stone)
        const double u = std::fabs(x * steady::cos(t.angle) + z * steady::sin(t.angle) - t.at);
        if (s.in > 0) s.rock = std::max(s.rock, .55 * smooth(1.0, .2, u) * (.6 + .4 * fine));
    }
    s.leaves = smooth(1.5, -5, s.in + 2 * mid);
    s.rock = std::max(s.rock, smooth(.75, 1.3, s.slope));
    s.dry = std::max(0.0, std::min(1.0, smooth(.1, .7, big + .3 * mid) + year.dry * (.75 + .5 * mid))) * smooth(0, 4, s.in);  // (the parts that were mown for hay, gone yellow)
    const double grown = std::max(0.0, 1 - s.earth - s.leaves * .85 - s.rock * .7), rim = smooth(9, 2.5, s.in) * smooth(-5, -1, s.in), clear = furrows ? 0 : 1;
    double* m = s.mask;
    m[0] = grown * (.95 + .1 * fine + .1 * mid - .35 * s.dry) * clear + (furrows ? .22 + .3 * mid : 0);
    m[1] = grown * clear * std::max(.85 * rim, smooth(.25, .8, mid + .4 * big) * smooth(6, 11, yard) * .35);  // (tall only along the fence and in tufts: nobody hides in the middle)
    m[2] = grown * clear * s.dry * .7;
    const double flowers = year.flowers * smooth(.1, .55, field_noise(f.key + 13, x, z, 11) + .3 * fine) * grown * clear * smooth(6, 10, yard);
    const bool yellow = field_noise(f.key + 14, x, z, 26) > 0;
    m[3] = yellow ? 0 : flowers;
    m[4] = yellow ? flowers : 0;
    m[5] = clear * grown * (.5 * s.dry + .8 * smooth(.35, .8, mid - .3 * big) * rim);
    if (f.centrepiece == 3) m[5] = std::max(m[5], .9 * smooth(6, 8, yard) * smooth(12, 9.5, yard) * (1 - s.earth * .6));
    if (furrows) m[5] = .5 * smooth(-.1, .5, mid - .3 * fine);
    m[6] = s.leaves * smooth(-.1, .6, mid + .4 * big) * (1 - s.rock);
    m[7] = s.leaves * .55 * smooth(-.2, .5, fine + mid) + (furrows ? .4 * smooth(0, .5, mid) : 0);
    m[8] = s.leaves * smooth(-.4, .5, big + .6 * fine) * .8;
    m[9] = clear * grown * smooth(.3, .9, s.dry + .3 * fine) * smooth(-.6, .3, fine - mid) * (.35 + .65 * std::max(rim, smooth(6, 11, yard) * .6));
    m[10] = std::max(s.leaves * (.85 + .3 * fine), year.fallen * smooth(-.7, .6, mid + .5 * fine + smooth(12, 0, s.in)) * (1 - .7 * s.earth)) * (1 - s.rock);
    m[11] = clear * (.8 * rim * smooth(-.1, .5, mid + .3 * fine) * grown + .45 * s.leaves * smooth(.1, .6, fine - big));
    m[12] = std::max(0.0, 1 - s.rock - .75 * s.leaves) * smooth(.9, .2, s.earth + .25 * fine);
    return s;
}

static uint8_t byte(double v) { return (uint8_t)std::max(0.0, std::min(255.0, v)); }

static bool write_ground(const Field& f, const std::string& base) {
    const size_t P = (size_t)N * N;
    std::vector<uint8_t> hm(P * 2), colour(P * 3), weight(P * 3), masks[kLayerCount];
    for (auto& m : masks) m.resize(P);
    const Season& year = season(f);
    rows([&](int row) {
        for (int col = 0; col < N; ++col) {
            const int x = col - 512, z = 511 - row;  // (colour and weight from the north)
            const Spot s = look(f, year, x, z);
            const size_t i = (size_t)row * N + col, south = (size_t)(N - 1 - row) * N + col;  // (the heights from the south)
            const int v = (int)std::max(0.0, std::min(65535.0, s.y * 160 + 22400.5));
            hm[south * 2] = (uint8_t)(v >> 8);
            hm[south * 2 + 1] = (uint8_t)v;
            const double rock = s.rock * (1 - s.earth), leaves = s.leaves * (1 - s.earth) * (1 - rock), grass = std::max(0.0, 1 - rock - leaves - s.earth);
            weight[i * 3] = byte(255 * grass);
            weight[i * 3 + 1] = byte(255 * rock);
            weight[i * 3 + 2] = byte(255 * leaves);
            // (the landscape's palette, land_cover.cpp: a meadow no brighter than its grass; dry parts go to straw)
            const double light = 1 + .13 * field_noise(f.key + 20, x, z, 23) + .08 * field_noise(f.key + 21, x, z, 5), d = .75 * s.dry;
            const double meadow[3] = {62 + 19 * d, 73 + 5 * d, 28 + 7 * d};
            static const double wood[3] = {44, 43, 26}, stone[3] = {92, 88, 78}, earth[3] = {88, 70, 48};
            for (int c = 0; c < 3; ++c) colour[i * 3 + c] = byte(light * (grass * meadow[c] * year.meadow[c] + leaves * wood[c] + rock * stone[c] + s.earth * earth[c]));
            // (the masks lie turned: their sampler goes down a column of the picture, land_level.cpp)
            const size_t turned = (size_t)(511 - x) * N + std::min(N - 1, z + 513);
            if (z + 513 < N)  // (the last two rows share a pixel: two threads wrote it, and the map came out otherwise each time)
                for (int k = 0; k < kLayerCount; ++k) masks[k][turned] = byte(255 * s.mask[k]);
        }
    });
    // The ground as it is drawn: triangles of a metre round the field, 8 m beyond, what lies between them straightened
    std::vector<float> v;
    std::vector<int> t;
    const int F = kFieldFine, S = 2 * F + 1;
    for (int x = -F; x <= F; ++x)
        for (int z = -F; z <= F; ++z) {
            double y = f.height(x, z);
            const bool side = std::abs(x) == F, end = std::abs(z) == F;
            if (side && !end) {
                const double a = std::floor(z / 8.0) * 8, u = (z - a) / 8;
                y = f.height(x, a) * (1 - u) + f.height(x, a + 8) * u;
            } else if (end && !side) {
                const double a = std::floor(x / 8.0) * 8, u = (x - a) / 8;
                y = f.height(a, z) * (1 - u) + f.height(a + 8, z) * u;
            }
            v.insert(v.end(), {(float)x, (float)y, (float)z});
        }
    auto quads = [&](int first, int side, int skip_from, int skip_to) {  // (its corner at x, z; then x, z + 1; x + 1, z + 1)
        for (int i = 0; i + 1 < side; ++i)
            for (int j = 0; j + 1 < side; ++j) {
                if (i >= skip_from && i < skip_to && j >= skip_from && j < skip_to) continue;
                const int a = first + i * side + j;
                t.insert(t.end(), {a, a + 1, a + side + 1, a, a + side + 1, a + side});
            }
    };
    quads(0, S, 0, 0);
    const int first = (int)v.size() / 3, C = 129;  // (-512 to 512)
    for (int i = 0; i < C; ++i)
        for (int j = 0; j < C; ++j) v.insert(v.end(), {(float)(i * 8 - 512), (float)f.height(i * 8 - 512, j * 8 - 512), (float)(j * 8 - 512)});
    quads(first, C, (512 - F) / 8, (512 + F) / 8);
    const int head[4] = {0x444E5247, 1, (int)v.size() / 3, (int)t.size() / 3};
    std::string mesh(reinterpret_cast<const char*>(head), sizeof head);
    mesh.append(reinterpret_cast<const char*>(v.data()), v.size() * sizeof(float));
    mesh.append(reinterpret_cast<const char*>(t.data()), t.size() * sizeof(int));
    bool ok = write_file(base + "_hm.png.ground", mesh) && write_png(base + "_hm.png", N, N, 1, 16, hm) && write_png(base + "_c.png", N, N, 3, 8, colour) && write_png(base + "_w.png", N, N, 3, 8, weight);
    for (int k = 0; k < kLayerCount; ++k) ok = ok && write_png(base + "_" + kLayers[k].name + ".png", N, N, 1, 8, masks[k]);
    return ok;
}

struct Objects {
    std::string xml;
    int id = 0;
    void add(const char* tag, const std::string& file, double x, double y, double z, double sx, double sy, double sz, double qx, double qy, double qz, double qw, const double* tint = nullptr, const std::string& inner = "", const char* more = "") {
        xml += fmt("    <%s id=\"%d\" t0=\"%.4f\" t1=\"%.4f\" t2=\"%.4f\" s0=\"%.4f\" s1=\"%.4f\" s2=\"%.4f\" q0=\"%.7f\" q1=\"%.7f\" q2=\"%.7f\" q3=\"%.7f\"%s", tag, ++id, x, y, z, sx, sy, sz, qx, qy, qz, qw, more);
        if (tint) xml += fmt(" color_r=\"%.4f\" color_g=\"%.4f\" color_b=\"%.4f\"", tint[0], tint[1], tint[2]);
        if (!file.empty()) xml += " type_file=\"Data/Objects/" + file + "\"";
        xml += ">\n        <parameters>" + inner + "</parameters>\n    </" + tag + ">\n";
    }
    // One of the joined trees (tree_baker.h): every part but the last, which is the far crown that stands alone
    // `whole`: its full leaves at any distance, not the thinned ones: what is looked at all the time
    void tree(const land::Species& s, double x, double y, double z, double yaw, double scale, double tint, bool whole, const Season& year) {
        const int kind = int(&s - land::trees);  // (2 and 5 are dead, 3 on are needles)
        static const double plain[3] = {1, 1, 1};
        const double a = steady::cos(yaw), b = steady::sin(yaw);
        for (size_t i = 0; i + 1 < s.parts.size(); ++i) {
            const land::Part& p = s.parts[i];
            if (whole && p.nearDist > 0) continue;
            std::string file = std::string(p.file).substr(13);
            if (whole && p.farDist < 100) file.insert(file.size() - 4, "_whole");
            const double* t = i == 0 || file.find("_more") != std::string::npos || kind == 2 || kind == 5 ? plain : kind >= 3 ? year.needle : year.leaf;
            const double colour[3] = {p.tint.x * tint * t[0], p.tint.y * tint * t[1], p.tint.z * tint * t[2]};
            add("EnvObject", file, x + scale * (a * p.centre.x + b * p.centre.z), y + scale * p.centre.y, z + scale * (a * p.centre.z - b * p.centre.x), scale, scale, scale, 0, steady::sin(yaw / 2), 0, steady::cos(yaw / 2), colour);
        }
    }
};

static void forest(const Field& f, Objects& out) {
    Random rng(f.settings, kStreamColour);
    const Season& year = season(f);
    auto roll = [&](double a, double b) { return a + (b - a) * rng.range(0, 10000) / 10000; };
    // land_trees.cpp's: 0 elm, 1 great elm, 2 dead elm, 3 fir, 4 sparse fir, 5 dead fir, 6 pine. Mixed, leafy, dark
    static const int mix[3][7] = {{46, 5, 5, 20, 8, 3, 13}, {72, 9, 6, 6, 2, 1, 4}, {16, 2, 2, 38, 14, 8, 20}};
    struct Stem { double x, z, room; };
    std::vector<std::vector<Stem>> grid(64 * 64);  // (4 m to a cell, 128 m each way)
    auto near = [&](double x, double z, double room) {
        const int i = (int)(x + 128) / 4, j = (int)(z + 128) / 4;
        for (int a = std::max(0, i - 2); a <= std::min(63, i + 2); ++a)
            for (int b = std::max(0, j - 2); b <= std::min(63, j + 2); ++b)
                for (const Stem& s : grid[b * 64 + a]) {
                    const double r = .5 * (s.room + room);
                    if ((s.x - x) * (s.x - x) + (s.z - z) * (s.z - z) < r * r) return true;
                }
        return false;
    };
    for (int n = 0; n < 9000; ++n) {
        const double x = roll(-122, 122), z = roll(-122, 122), in = f.inside(x, z);
        if (in > -2.6 || in < -66 || f.path(x, z) < 1.6) continue;
        int pick = rng.range(0, 99), k = 0;
        while (k < 6 && pick >= mix[f.forest][k]) pick -= mix[f.forest][k++];
        if (k == 1 && in > -7) k = 0;
        const double scale = roll(.78, 1.18) * (k == 1 ? .62 : 1) * (.68 + .32 * smooth(-3, -20, in)), room = k == 1 ? 8 : 3.7 + 1.2 * smooth(-8, -30, in);
        if (near(x, z, room)) continue;
        grid[((int)(z + 128) / 4) * 64 + (int)(x + 128) / 4].push_back({x, z, room});
        double low = f.ground(x, z);  // (its foot where the slope under its roots is lowest)
        const double wide = std::max(.7, land::trees[k].wide * scale);
        for (int i = 0; i < 4; ++i) low = std::min(low, f.ground(x + wide * steady::cos(i * kPi / 2), z + wide * steady::sin(i * kPi / 2)));
        out.tree(land::trees[k], x, low - .18 - land::trees[k].root * scale, z, roll(0, 2 * kPi), scale, roll(.84, 1.06), in > -42, year);
    }
    // Its edge and its floor: bushes thick along the fence, so one does not look through under the crowns
    struct Plant { const char* file; double h, lo, hi, tint[3]; };
    static const Plant plants[] = {{"Plants/Trees/temperate/thick_bush.xml", 4.59, .5, .95, {.78, .91, .71}}, {"Plants/Trees/temperate/short_bush.xml", 3.78, .45, .85, {.78, .91, .71}},
                                   {"Plants/Trees/temperate/young_evergreen.xml", 3.77, .6, 1.15, {1, 1, 1}}, {"Plants/Trees/temperate/tall_fern_green.xml", 1.54, .5, .85, {1.8, 1.5, 1.1}},
                                   {"Plants/Trees/temperate/evergreen_roots_mossy.xml", 1.52, .6, .9, {1, 1, 1}}, {"Environment/Rocks/medium_lichen_rock.xml", 1.0, .7, 1.3, {.85, .88, .82}}};
    int planted = 0;
    for (int n = 0; n < 7000 && planted < 620; ++n) {
        const double x = roll(-100, 100), z = roll(-100, 100), in = f.inside(x, z);
        if (in > -.9 || in < -36 || (in < -7 && !rng.chance(22)) || f.path(x, z) < 1.8 || near(x, z, 1.2)) continue;
        const int pick = rng.range(0, 99), k = pick < 36 ? 0 : pick < 56 ? 1 : pick < 74 ? 2 : pick < 92 ? 3 : pick < 96 ? 4 : 5;
        const double scale = roll(plants[k].lo, plants[k].hi), shade = roll(.82, 1.04), yaw = roll(0, 2 * kPi);
        const double tint[3] = {plants[k].tint[0] * shade * (k < 2 ? .5 + .5 * year.leaf[0] : 1), plants[k].tint[1] * shade, plants[k].tint[2] * shade * (k < 2 ? .5 + .5 * year.leaf[2] : 1)};  // (bushes turn half as much as the trees)
        grid[((int)(z + 128) / 4) * 64 + (int)(x + 128) / 4].push_back({x, z, .9});
        out.add("EnvObject", plants[k].file, x, f.ground(x, z) + plants[k].h * scale / 2 - (k >= 4 ? .35 : .1), z, scale, scale, scale, 0, steady::sin(yaw / 2), 0, steady::cos(yaw / 2), tint);
        ++planted;
    }
}

bool write_field(const Layout& l, const std::string& folder, const std::string& name, const std::string& title) {
    const Field& f = *l.field;
    const std::string t = "Data/Textures/Terrain/_gen/" + name;
    if (!write_ground(f, folder + "/" + t)) return false;

    Objects o;
    double far = 0;
    for (FieldPoint p : f.corners) far = std::max(far, std::max(std::fabs(p.x), std::fabs(p.z)));
    o.add("CameraObject", "", 0, l.centre_y / 100.0 + 22, -far * .8, 1, 1, 1, 0, 1, 0, 0);
    o.add("NavmeshRegionObject", "", 0, 6, 0, 2 * far + 4, 40, 2 * far + 4, 0, 0, 0, 1);
    for (size_t i = 0; i < l.starts.size() + 2; ++i) {  // (the duel's two among them, as map_level.cpp has them)
        const Start& s = i < l.starts.size() ? l.starts[i] : l.duel[i - l.starts.size()];
        const double h = s.yaw_deg * kPi / 360;
        o.add("PlaceholderObject", "IGF_Characters/IGF_Guard.xml", s.x / 100.0, s.y / 100.0 + 1.0, s.z / 100.0, 1, 1, 1, 0, steady::sin(h), 0, steady::cos(h), nullptr,
              "<parameter name=\"Name\" type=\"string\" val=\"arena_spawn\" /><parameter name=\"LocName\" type=\"string\" val=\"" + fmt("gen_%02d", (int)i) + "\" />", " special_type=\"0\"");
    }
    for (const FieldProp& p : f.props) {
        if (p.file) o.add("EnvObject", p.file, p.x, p.y, p.z, p.scale, p.scale, p.scale, p.qx, p.qy, p.qz, p.qw, p.tint);
        else o.tree(land::trees[1], p.x, p.y, p.z, 0, p.scale, 1, true, season(f));
    }
    static const double white[3] = {1, 1, 1};
    for (size_t i = 0; i < f.corners.size(); ++i) {  // (the wall nobody sees, just behind the fence)
        const FieldPoint a = f.corners[i], b = f.corners[(i + 1) % f.corners.size()];
        const double dx = b.x - a.x, dz = b.z - a.z, run = std::sqrt(dx * dx + dz * dz), mx = (a.x + b.x) / 2, mz = (a.z + b.z) / 2;
        double nx = dz / run, nz = -dx / run;
        if (f.inside(mx + nx * .5, mz + nz * .5) > 0) { nx = -nx; nz = -nz; }
        const double yaw = steady::atan2(dx, dz);
        o.add("EnvObject", "invisibleblock.xml", mx + nx * 1.5, 18, mz + nz * 1.5, .5, 40, run / 2 + 2.5, 0, steady::sin(yaw / 2), 0, steady::cos(yaw / 2), white);
    }
    forest(f, o);

    auto detail = [&](const char* c, const char* n, const char* m) {
        const std::string d = "Data/Textures/Terrain/DetailTextures/";
        return "        <DetailMap colorpath=\"" + d + c + "\" normalpath=\"" + d + n + "\" materialpath=\"Data/Materials/" + m + ".xml\" />\n";
    };
    std::string xml = "<?xml version=\"2.0\" ?>\n<Type>saved</Type>\n<Name>" + name + "</Name>\n<Title>" + title + "</Title>\n<Description></Description>\n<Shader>post</Shader>\n<Terrain>\n    <Heightmap>" + t +
                      "_hm.png</Heightmap>\n    <DetailMap></DetailMap>\n    <ColorMap>" + t + "_c.png</ColorMap>\n    <WeightMap>" + t + "_w.png</WeightMap>\n    <DetailMaps>\n" +
                      detail("grass.tga", "grass_normal.png", "grass") + detail("chipped_rock.tga", "chipped_rock_normal.tga", "rock") + detail("dead_leaves_c.tga", "dead_leaves_n.tga", "dirt") + detail("dirt.tga", "dirt_normal.png", "dirt") +
                      "    </DetailMaps>\n    <DetailObjects>\n";
    for (const Layer& a : kLayers)
        xml += fmt("        <DetailObject obj_path=\"Data/Objects/%s\" weight_path=\"%s_%s.png\" normal_conform=\"%.2f\" density=\"%.2f\" min_embed=\"0\" max_embed=\"0.06\" min_scale=\"%.2f\" max_scale=\"%.2f\" view_distance=\"%d\" jitter_degrees=\"9\" overbright=\"0.08\" tint_weight=\"%.2f\" />\n",
                   a.file, t.c_str(), a.name, a.conform, a.density, a.lo, a.hi, a.distance, a.tint);
    // The hour: a misty morning, noon, afternoon, a low evening sun. Its direction turns with the seed
    static const struct { double up, fog; } moods[] = {{.92, 1.5}, {2.1, .8}, {1.15, .9}, {.74, 1.02}};  // (up: high enough to come over the trees)
    Random sky(f.settings, kStreamColour + 1);
    const double turn = sky.range(0, 628) / 100.0, sx = steady::cos(turn), sz = steady::sin(turn), up = moods[f.mood].up, l3 = std::sqrt(1 + up * up);
    xml += "    </DetailObjects>\n</Terrain>\n<OutOfDate NavMesh=\"false\" />\n<AmbientSounds>\n    <Ambient path=\"Data/Sounds/ambient/amb_grassfield_loop\" />\n</AmbientSounds>\n<Script>multi_arena.as</Script>\n<LevelScriptParameters>\n"
           "    <parameter name=\"Achievements\" type=\"string\" val=\"flawless, no_injuries, no_kills\" />\n    <parameter name=\"Level Boundaries\" type=\"int\" val=\"1\" />\n    <parameter name=\"Objectives\" type=\"string\" val=\"destroy_all\" />\n" +
           fmt("    <parameter name=\"Fog amount\" type=\"float\" val=\"%.2f\" />\n", moods[f.mood].fog) +
           "    <parameter name=\"Custom Shader\" type=\"string\" val=\"#NATURAL #PBR #TERRAIN_NO_EDGE_FADE\" />\n</LevelScriptParameters>\n"
           // (nobody climbs less than a fence: the bots go round by the gaps, or jump)
           "<NavMeshParameters generate=\"true\" cell_size=\"0.3\" cell_height=\"0.2\" agent_height=\"1.7\" agent_radius=\"0.4\" agent_max_climb=\"0.7\" agent_max_slope=\"60\" />\n"
           "<Sky>\n    <DomeTexture>Data/Textures/skies/BlueClouds.tga</DomeTexture>\n    <SunAngularRad>0.15</SunAngularRad>\n    <SunColorAngle>322.925</SunColorAngle>\n" +
           fmt("    <RayToSun r0=\"%.4f\" r1=\"%.4f\" r2=\"%.4f\" />\n", sx / l3, up / l3, sz / l3) + "</Sky>\n<ActorObjects>\n";
    return write_file(folder + "/Data/Levels/_gen/" + name + ".xml", xml + o.xml + "</ActorObjects>\n<RecentItems />\n");
}

}  // namespace mapgen
