#include "field.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <queue>

namespace mapgen {

static const double kPi = 3.14159265358979323846;
static double smooth(double a, double b, double v) {
    const double t = std::max(0.0, std::min(1.0, (v - a) / (b - a)));
    return t * t * (3 - 2 * t);
}
static double len(double x, double z) { return std::sqrt(x * x + z * z); }

double field_noise(uint64_t key, double x, double z, double cell) {
    auto corner = [&](int64_t i, int64_t j) {
        uint64_t h = key ^ ((uint64_t)i * 0x9E3779B97F4A7C15ull) ^ ((uint64_t)j * 0xC2B2AE3D27D4EB4Full) ^ ((uint64_t)(cell * 16) << 40);
        h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9ull;
        h = (h ^ (h >> 27)) * 0x94D049BB133111EBull;
        return (double)((h ^ (h >> 31)) & 65535) / 32767.5 - 1;
    };
    const double u = x / cell + 4096, v = z / cell + 4096;
    const int64_t i = (int64_t)u, j = (int64_t)v;
    const double a = smooth(0, 1, u - i), b = smooth(0, 1, v - j);
    return (corner(i, j) * (1 - a) + corner(i + 1, j) * a) * (1 - b) + (corner(i, j + 1) * (1 - a) + corner(i + 1, j + 1) * a) * b;
}

static double segment(FieldPoint a, FieldPoint b, double x, double z) {
    const double dx = b.x - a.x, dz = b.z - a.z;
    const double t = std::max(0.0, std::min(1.0, ((x - a.x) * dx + (z - a.z) * dz) / std::max(1e-9, dx * dx + dz * dz)));
    return len(x - a.x - t * dx, z - a.z - t * dz);
}

double Field::inside(double x, double z) const {
    double d = 1e9;
    bool in = false;
    for (size_t i = 0, j = corners.size() - 1; i < corners.size(); j = i++) {
        const FieldPoint &a = corners[i], &b = corners[j];
        d = std::min(d, segment(a, b, x, z));
        if ((a.z > z) != (b.z > z) && x < (b.x - a.x) * (z - a.z) / (b.z - a.z) + a.x) in = !in;
    }
    return in ? d : -d;
}

double Field::path(double x, double z) const {
    double d = 1e9;
    for (const auto& p : paths)
        for (size_t i = 1; i < p.size(); ++i) d = std::min(d, segment(p[i - 1], p[i], x, z));
    return d;
}

const Field::Plot* Field::plot(double x, double z, double margin) const {
    for (const Plot& p : plots) {
        const double c = steady::cos(p.yaw), s = steady::sin(p.yaw), dx = x - p.x, dz = z - p.z;
        if (std::fabs(dx * c - dz * s) <= p.half_w + margin && std::fabs(dx * s + dz * c) <= p.half_d + margin) return &p;
    }
    return nullptr;
}

double Field::raw(double x, double z) const {
    const double in = inside(x, z);
    double y = 0.45 * field_noise(key, x, z, 34) + 0.12 * field_noise(key + 1, x, z, 13);
    for (const Terrace& t : terraces) {
        // (a bank a step wide; where a path crosses, worn down to a ramp)
        const double u = x * steady::cos(t.angle) + z * steady::sin(t.angle) - t.at, wide = 0.6 + 2.6 * smooth(4.5, 2.0, path(x, z));
        y -= t.drop * smooth(-wide, wide, u);
    }
    for (const Round& r : rounds) y += r.rise * smooth(r.outer, r.inner, len(x - r.x, z - r.z));
    // (never quite even: a few centimetres where one fights, a trodden path a little lower, more in the forest)
    const double bumps = 0.6 * field_noise(key + 5, x, z, 4.3) + 0.4 * field_noise(key + 6, x, z, 2.2), worn = smooth(1.5, 0.5, path(x, z));
    double much = 0.045 + 0.10 * smooth(1, 9, -in);
    for (const FieldPoint& p : furrows) much *= smooth(4.8, 7.5, len(x - p.x, z - p.z));
    y += much * (1 - 0.6 * worn) * bumps - 0.04 * worn;
    if (in < 0) {  // (the forest: rougher, and rising all round, so that nothing shows behind it)
        const double out = -in;
        y += 0.5 * smooth(2, 14, out) * field_noise(key + 2, x, z, 7) + smooth(3, 62, out) * (15 + 4 * field_noise(key + 3, x, z, 60)) +
             smooth(45, 200, out) * (26 + 12 * field_noise(key + 4, x, z, 130));
    }
    return y;
}

double Field::height(double x, double z) const {
    double y = raw(x, z);
    for (const Plot& p : plots) {
        const double c = steady::cos(p.yaw), s = steady::sin(p.yaw), dx = x - p.x, dz = z - p.z;
        const double a = std::max(0.0, std::fabs(dx * c - dz * s) - p.half_w), b = std::max(0.0, std::fabs(dx * s + dz * c) - p.half_d);
        y += (p.level - y) * smooth(3.5, 0.3, len(a, b));
    }
    return y;
}

double Field::ground(double x, double z) const {
    const double step = std::fabs(x) < kFieldFine && std::fabs(z) < kFieldFine ? 1 : 8;
    const double i = std::floor(x / step) * step, j = std::floor(z / step) * step, u = (x - i) / step, v = (z - j) / step;
    const double a = height(i, j), d = height(i + step, j + step);
    if (v >= u) {
        const double b = height(i, j + step);
        return a + (b - a) * v + (d - b) * u;
    }
    const double b = height(i + step, j);
    return a + (b - a) * u + (d - b) * v;
}

namespace {

// A piece of the game and the box round it, metres
struct Piece { const char* file; double w, h, d; };
#define FARM "Environment/Farm/"
#define HUT "Buildings/rabbit_village/rabbit_hut_"
#define CAMP "Environment/camp/"
#define WOOD "Plants/Trees/temperate/"
#define ROCK "Environment/Rocks/"
#define RUIN "Buildings/Ruins/mysterious/ruin_"
const Piece kRail2{FARM "FenceSystem_Corner_01.xml", 2.62, 1.18, .21}, kRail1{FARM "FenceSystem_Corner_02.xml", 2.58, 1.18, .21}, kPost{FARM "FenceSystem_Post_01.xml", .16, 1.18, .16};
const Piece kFurrows{FARM "FarmRows.xml", 8, .4, 8}, kHay{FARM "HayStack_01.xml", 2.83, .85, 2.81}, kBoard{"Buildings/Fence1.xml", .93, 1.85, .06};
const Piece kHutWalls{HUT "walls.xml", 14.1, 2.71, 12.58}, kHearth{HUT "square_hearth.xml", 2.83, 6.76, 2.89}, kRoundHearth{HUT "round_hearth.xml", 2.12, 6.74, 1.84};
const Piece kWoodPile{CAMP "wood_pile.xml", .31, .18, .61}, kBedRoll{CAMP "bed_roll.xml", .71, .24, .29}, kTripod{CAMP "cook_tripod.xml", .64, 1.08, .69}, kFirePit{CAMP "fire_pit.xml", 1.02, .2, 1.05}, kAsh{CAMP "fire_ash.xml", .6, .15, .72};
const Piece kBasket{"Environment/baskets/basket_tall_dirty.xml", .57, .61, .54}, kTray{"Environment/baskets/basket_tray_dirty.xml", .62, .17, .58}, kBowl{"Environment/baskets/basket_bowl.xml", .53, .35, .5};
const Piece kLog{"Forest/small_evergreen_log_mossy.xml", 10.57, 2.43, 1.22}, kLogRot{"Forest/small_evergreen_log_rotting.xml", 10.57, 2.43, 1.22}, kGiant{"Forest/evergreen_log_mossy.xml", 28.65, 4.08, 6.0};
const Piece kSnag{"Forest/evergreen_stump_mossy.xml", 4.4, 8.6, 4.09}, kSnagRot{"Forest/evergreen_stump_rotting.xml", 4.4, 8.6, 4.09}, kRoots{"Forest/evergreen_roots_mossy.xml", 3.11, 1.52, 5.18}, kBranch{"Forest/broken_branch_mossy.xml", 3.38, 1.4, .62};
const Piece kBush{WOOD "thick_bush.xml", 4.05, 4.59, 4.05}, kLowBush{WOOD "short_bush.xml", 5.06, 3.78, 4.65}, kYoungFir{WOOD "young_evergreen.xml", 2.32, 3.77, 2.26}, kSapling{WOOD "deciduous_sapling.xml", 1.09, 1.06, .8};
const Piece kBoulder{ROCK "strata_rocks/strata_rock_boulder_mossy.xml", 3.21, 3.79, 2.63}, kStone{ROCK "medium_lichen_rock.xml", 2.12, 1.0, 1.39}, kPebble{ROCK "lichen_rock_e.xml", .66, .51, .63};
const Piece kWall{RUIN "wall.xml", 5.99, 6.0, 1.87}, kWallBase{RUIN "wall_base.xml", 4.88, 3.73, 1.87}, kWallHalf{RUIN "wall_half.xml", 4.73, 6.0, 1.87}, kArch{RUIN "arch.xml", 3.94, 4.6, 1.1};
const Piece kPillar{RUIN "pillar_base.xml", 1.63, 3.69, 2.25}, kBlock{RUIN "block.xml", 1.83, 1.48, 1.44}, kBrick{RUIN "brick.xml", .64, .5, .5}, kPaving{RUIN "floor.xml", 8.39, 1.75, 7.91};
const Piece kGravePost{"Environment/DogGrave/DogGravePost.xml", .2, 2.34, .2};

const char* const kCentrepieces[] = {"farmhouse", "old tree", "ruin", "dry pond", "fallen giant"};

struct Builder {
    Layout& l;
    Field& f;
    Random rng;
    std::vector<FieldPoint> keep;  // the starts: nothing close to them
    Builder(Layout& layout, Field& field) : l(layout), f(field), rng(layout.settings, kStreamDress) {}

    double roll(double a, double b) { return a + (b - a) * rng.range(0, 10000) / 10000; }
    double turn() { return roll(0, 2 * kPi); }

    // Puts a piece down. `sink`: how much of it is below the ground; `pitch` lifts its right end, `lean` tips it over
    // forward. Its y is over the ground there until all is placed (finish)
    void put(const Piece& p, double x, double z, double yaw, double scale, double sink, double pitch = 0, double lean = 0, double r = 1, double g = 1, double b = 1, double up = 0) {
        const double y0 = steady::sin(yaw / 2), w0 = steady::cos(yaw / 2), z1 = steady::sin(pitch / 2), w1 = steady::cos(pitch / 2), x2 = steady::sin(lean / 2), w2 = steady::cos(lean / 2);
        const double ax = y0 * z1, ay = y0 * w1, az = w0 * z1, aw = w0 * w1;
        // (half its height as it stands: leaning or lying it is lower)
        const double half = 0.5 * scale * (std::fabs(steady::cos(pitch) * steady::cos(lean)) * p.h + std::fabs(steady::sin(pitch)) * p.w + std::fabs(steady::sin(lean)) * p.d);
        f.props.push_back({p.file, x, half - sink + up, z, ax * w2 + aw * x2, ay * w2 + az * x2, az * w2 - ay * x2, aw * w2 - ax * x2, scale, {r, g, b}});
    }
    void finish() {
        for (FieldProp& p : f.props) p.y += f.ground(p.x, p.z);
        for (Solid& s : l.solids) s.y = (int)std::lround(f.ground(s.x / 100.0, s.z / 100.0) * 100);
    }
    void solid(double x, double z, double yaw, double half_w, double half_d, double height) {
        int deg = (int)std::lround(yaw * 180 / kPi) % 360;
        if (deg < 0) deg += 360;
        l.solids.push_back({Solid::kProp, (int)std::lround(x * 100), 0, (int)std::lround(z * 100), deg, (int)(half_w * 100), (int)(half_d * 100), (int)(height * 100)});
    }
    size_t before_fences = 1u << 30;  // (how many solids there were: a fence minds those, not itself or another)
    double solids_away(double x, double z) const {  // metres to the nearest one's box
        double d = 1e9;
        for (size_t i = 0; i < std::min(before_fences, l.solids.size()); ++i) {
            const Solid& s = l.solids[i];
            const double a = s.yaw_deg * kPi / 180, c = steady::cos(a), q = steady::sin(a), dx = x - s.x / 100.0, dz = z - s.z / 100.0;
            d = std::min(d, len(std::max(0.0, std::fabs(dx * c - dz * q) - s.half_w / 100.0), std::max(0.0, std::fabs(dx * q + dz * c) - s.half_d / 100.0)));
        }
        return d;
    }
    double starts_away(double x, double z) const {
        double d = 1e9;
        for (FieldPoint p : keep) d = std::min(d, len(x - p.x, z - p.z));
        return d;
    }
    void level(double x, double z, double yaw, double half_w, double half_d, int what) { f.plots.push_back({x, z, yaw, half_w, half_d, f.raw(x, z), what}); }

    // A row of fence, as the game's farms have it: a section every 2.37 m, the post at its right end
    void fence(FieldPoint a, FieldPoint b, int broken, bool outer) {
        const double dx = b.x - a.x, dz = b.z - a.z, run = len(dx, dz);
        const int n = std::max(1, (int)std::lround(run / 2.37));
        const double ux = dx / run, uz = dz / run, step = run / n, yaw = steady::atan2(-uz, ux);
        bool open = true;
        for (int i = 0; i < n; ++i) {
            const double x = a.x + ux * step * (i + .5), z = a.z + uz * step * (i + .5);
            const bool clear = outer || (solids_away(x, z) > 1.4 && starts_away(x, z) > 3.2 && len(x, z) > 7.5 && !f.plot(x, z, -.2));
            if (f.path(x, z) < (outer ? 1.7 : 2.9) || !clear || rng.chance(broken / 2)) {
                open = true;
                continue;
            }
            const double left = f.ground(x - ux * step / 2, z - uz * step / 2), right = f.ground(x + ux * step / 2, z + uz * step / 2);
            const double pitch = steady::atan2(right - left, step), lean = roll(-.07, .07), sink = roll(.12, .2), grey = roll(.72, .95);
            if (open) put(kPost, x - ux * step / 2, z - uz * step / 2, yaw + roll(-.2, .2), 1, .15, 0, roll(-.09, .09), grey, grey, grey);
            open = false;
            if (rng.chance(broken / 3)) {  // (fallen over into the grass)
                put(kRail2, x, z, yaw + roll(-.15, .15), 1, .02, pitch, (rng.chance(50) ? 1 : -1) * roll(1.35, 1.5), grey, grey, grey);
                open = true;
                continue;
            }
            put(rng.chance(broken) ? kRail1 : kRail2, x, z, yaw + roll(-.02, .02), 1, sink, pitch + roll(-.02, .02), lean, grey, grey, grey);
            // (its box's height takes the pitch's share in; what the slope adds is in the ground already)
            f.props.back().y = .5 * 1.18 - sink;
            if (!outer) solid(x, z, yaw, step / 2, .1, 1.1);
        }
    }

    void stones(double x, double z, double spread, int n) {
        for (int i = 0; i < n; ++i) {
            const double a = turn(), d = spread * std::sqrt(roll(0, 1)), c = roll(.8, 1);
            put(i % 3 == 0 ? kStone : kPebble, x + d * steady::cos(a), z + d * steady::sin(a), turn(), roll(.6, 1.15), i % 3 == 0 ? .25 : .12, roll(-.2, .2), roll(-.2, .2), c, c, c);
        }
    }
    void camp(double x, double z) {
        put(kFirePit, x, z, turn(), 1, .04);
        put(kAsh, x, z, turn(), 1, .05);
        put(kTripod, x, z, turn(), 1.15, .04);
        const double a = turn();
        for (int i = 0; i < 2; ++i) put(kBedRoll, x + 1.9 * steady::cos(a + i * 1.1), z + 1.9 * steady::sin(a + i * 1.1), turn(), 1.5, .03, 0, 0, .75, .7, .62);
        put(kWoodPile, x + 1.8 * steady::cos(a + 3), z + 1.8 * steady::sin(a + 3), turn(), 1.5, .03);
        put(kBowl, x + 1.3 * steady::cos(a + 4.2), z + 1.3 * steady::sin(a + 4.2), turn(), 1, .03);
    }
    void grave(double x, double z) {
        put(kGravePost, x, z, turn(), 1, .7, .05, .06);
        for (int i = 0; i < 9; ++i) put(kPebble, x + .85 * steady::cos(i * .7), z + .6 + 1.2 * steady::sin(i * .7), turn(), roll(.55, .8), .1, 0, 0, .9, .9, .88);
    }

    // ---- the middle: one to a map. `a`: the direction from the yard it stands in
    void farmhouse(double a) {
        const double x = 11.2 * steady::sin(a), z = 11.2 * steady::cos(a), yaw = a + kPi;  // (its doorway, the model's +z, to the yard)
        auto in = [&](double u, double v) { return FieldPoint{x + u * steady::cos(yaw) + v * steady::sin(yaw), z - u * steady::sin(yaw) + v * steady::cos(yaw)}; };
        level(x, z, yaw, 6, 6, 2);
        put(kHutWalls, x, z, yaw, 1, .3, 0, 0, .9, .88, .82);
        for (int i = 1; i < 14; ++i) {  // (from one side of the doorway round to the other)
            const double t = kPi / 2 + i * 2 * kPi / 14;
            const FieldPoint p = in(5.25 * steady::cos(t), 5.0 * steady::sin(t));
            solid(p.x, p.z, yaw + kPi / 2 - t, .85, 1.1, 2.2);
        }
        FieldPoint p = in(0, -2.4);
        put(kHearth, p.x, p.z, yaw, 1, .2);
        solid(p.x, p.z, yaw, 1.3, 1.3, 6);
        const Piece* left[] = {&kBasket, &kTray, &kBedRoll, &kBowl, &kWoodPile};
        for (int i = 0; i < 5; ++i) {
            p = in(roll(-3, 3), roll(-.5, 2.2));
            put(*left[i], p.x, p.z, turn(), i == 2 || i == 4 ? 1.5 : 1.1, .03);
        }
        for (int i = 0; i < 9; ++i) {  // (boards, where the roof came down)
            p = in(roll(-3.6, 3.6), roll(-3, 7.5));
            put(kBoard, p.x, p.z, turn(), roll(.9, 1.2), .02, 0, 1.5, .85, 1, 1.1);
        }
        for (int s : {-1, 1}) {
            p = in(s * 8.8, roll(1, 4));
            if (f.inside(p.x, p.z) < 3 || starts_away(p.x, p.z) < 3.5) continue;
            put(kHay, p.x, p.z, turn(), roll(1.0, 1.35), .06, 0, 0, .8, .74, .6);
            solid(p.x, p.z, 0, 1.3, 1.3, .8);
        }
    }
    void old_tree(double a) {
        const double x = 8.4 * steady::sin(a), z = 8.4 * steady::cos(a);
        f.rounds.push_back({x, z, 1.5, 9, 1.15});
        solid(x, z, 0, 1.2, 1.2, 10);
        const double first = roll(0, 2);
        for (int i = 0; i < 4; ++i) {  // (roots, their thick end at the trunk)
            const double t = first + i * kPi / 2 + roll(-.3, .3);
            put(kRoots, x + 2.7 * steady::cos(t), z + 2.7 * steady::sin(t), kPi / 2 - t + (i % 2 ? .2 : -.2), roll(.75, .95), .62);
        }
        const double g = a + roll(1.2, 1.8) * (rng.chance(50) ? 1 : -1);  // (and a grave under it)
        grave(x + 5 * steady::sin(g), z + 5 * steady::cos(g));
        stones(x, z, 6, 5);
        f.props.push_back({nullptr, x, -.35, z, 0, 0, 0, 1, .62, {1, 1, 1}});
    }
    void ruin(double a) {
        const double yaw = a, half_w = 10.5, half_d = 7.6, pale = .82;
        level(0, 0, yaw, half_w + 1, half_d + 1, 0);
        auto in = [&](double u, double v) { return FieldPoint{u * steady::cos(yaw) + v * steady::sin(yaw), -u * steady::sin(yaw) + v * steady::cos(yaw)}; };
        auto clear = [&](FieldPoint p) { return f.inside(p.x, p.z) > 3 && starts_away(p.x, p.z) > 4; };
        auto stand = [&](const Piece& piece, double u, double v, double turned, bool blocks) {
            const FieldPoint p = in(u, v);
            if (!clear(p)) return;
            put(piece, p.x, p.z, yaw + turned, 1, .25, 0, 0, pale, pale, pale * .95);
            if (blocks) solid(p.x, p.z, yaw + turned, piece.w / 2 * .94, piece.d / 2 * .85, piece.h * .7);
        };
        // (each side: an arch or a gap to pass through, walls in different states of ruin beside it)
        const Piece* walls[] = {&kWall, &kWallBase, &kWallHalf, &kWallBase};
        for (int s : {-1, 1}) {
            const int open = rng.range(0, 2);
            for (int i = 0; i < 3; ++i) {
                const double u = (i - 1) * 6.6;
                if (i != open) {
                    if (rng.chance(88)) stand(*walls[rng.range(0, 3)], u, s * half_d, rng.chance(50) ? 0 : kPi, true);
                } else if (rng.chance(65)) {
                    stand(kArch, u, s * half_d, 0, false);
                    for (int e : {-1, 1}) {
                        const FieldPoint p = in(u + e * 1.7, s * half_d);
                        if (clear(in(u, s * half_d))) solid(p.x, p.z, yaw, .25, .45, 4);
                    }
                }
            }
            if (rng.chance(75)) stand(*walls[rng.range(1, 3)], s * half_w, roll(-3.6, 3.6), kPi / 2, true);
            for (int e : {-1, 1})
                if (rng.chance(80)) stand(kPillar, s * half_w, e * half_d, roll(-.1, .1), true);
        }
        for (int i = 0; i < 5; ++i) {
            const FieldPoint p = in((i % 2 ? 1 : -1) * roll(3.6, 8), (i % 3 ? 1 : -1) * roll(2.5, 5.5));
            if (solids_away(p.x, p.z) < 2.2) continue;
            put(kBlock, p.x, p.z, turn(), roll(.85, 1.05), roll(.15, .5), roll(-.15, .15), roll(-.15, .15), pale, pale, pale);
            solid(p.x, p.z, 0, .9, .9, 1.1);
        }
        for (int i = 0; i < 14; ++i) {
            const FieldPoint p = in(roll(-11, 11), roll(-8, 8));
            put(kBrick, p.x, p.z, turn(), roll(.8, 1.1), .12, roll(-.3, .3), roll(-.3, .3), pale, pale, pale);
        }
        put(kPaving, 0, 0, yaw, 1, 1.69, 0, 0, pale * .9, pale * .9, pale * .85);
    }
    void dry_pond(double a) {
        f.rounds.push_back({0, 0, 3.5, 12.5, -1.25});
        // (the tree that fell across it: a bridge of sorts, its ends on the banks)
        const double x = 5.4 * steady::sin(a), z = 5.4 * steady::cos(a), yaw = a + roll(-.2, .2);
        const double bank = f.raw(x + 5 * steady::cos(yaw), z - 5 * steady::sin(yaw));
        put(rng.chance(50) ? kLog : kLogRot, x, z, yaw, 1.15, 0, 0, 0, 1, 1, 1, std::max(.05, bank - f.raw(x, z)) - .25);
        solid(x, z, yaw, 6, .55, 2);
        for (int i = 0; i < 9; ++i) {
            const double t = turn(), r = roll(9, 13), px = r * steady::cos(t), pz = r * steady::sin(t);
            if (f.path(px, pz) > 2.2 && solids_away(px, pz) > 1.5 && starts_away(px, pz) > 3) stones(px, pz, 1.2, 3);
        }
        for (int s : {-1, 1}) {
            const double t = a + kPi / 2 * s + roll(-.4, .4), px = 10.5 * steady::sin(t), pz = 10.5 * steady::cos(t);
            if (f.path(px, pz) < 3 || f.inside(px, pz) < 4 || starts_away(px, pz) < 4) continue;
            put(kBoulder, px, pz, turn(), roll(.75, 1), .9);
            solid(px, pz, 0, 1.2, 1.2, 2.4);
        }
        level(0, 0, 0, 2.2, 2.2, 2);
    }
    void fallen_giant(double a) {
        const double x = 5.6 * steady::sin(a), z = 5.6 * steady::cos(a), yaw = a;
        level(x, z, yaw, 14.5, 1.5, 0);
        put(kGiant, x, z, yaw, .92, .75);
        solid(x, z, yaw, 12.6, .95, 2);
        camp(-1.2 * steady::sin(a) + 3.5 * steady::cos(a), -1.2 * steady::cos(a) - 3.5 * steady::sin(a));
        for (int i = 0; i < 5; ++i) {
            const double u = roll(-11, 11), v = roll(-3.4, 8.5), px = x + u * steady::cos(yaw) + v * steady::sin(yaw), pz = z - u * steady::sin(yaw) + v * steady::cos(yaw);
            if (solids_away(px, pz) > .6 && f.path(px, pz) > 2) put(kBranch, px, pz, turn(), roll(.7, 1), .15);
        }
    }

    // ---- the smaller spots in the plots round it
    bool spot(double reach, FieldPoint* out) {
        for (int t = 0; t < 60; ++t) {
            const double a = turn(), d = roll(13, 46), x = d * steady::cos(a), z = d * steady::sin(a);
            if (f.inside(x, z) < reach + 2.2 || f.path(x, z) < reach + 2.2 || solids_away(x, z) < reach + 2.4 || starts_away(x, z) < reach + 3.4 || f.plot(x, z, reach + 1)) continue;
            bool bank = false;
            for (const auto& q : f.terraces) bank = bank || std::fabs(x * steady::cos(q.angle) + z * steady::sin(q.angle) - q.at) < reach + 1.2;
            if (bank) continue;
            *out = {x, z};
            return true;
        }
        return false;
    }
    void furrows() {
        const double yaw = f.terraces.empty() ? roll(0, 3) : -f.terraces[0].angle;
        for (int n : {3, 3, 3, 3, 3, 3, 2, 2, 2, 2, 2, 2}) {
            FieldPoint p;
            if (!spot(2.6 * n, &p)) continue;
            bool clear = true;  // (all of it on one level, between the fences)
            for (int i = -2; i <= 2 && clear; ++i)
                for (int j = -2; j <= 2 && clear; ++j) {
                    const double u = i * (2 * n + .4), v = j * 4.1, x = p.x + u * steady::cos(yaw) + v * steady::sin(yaw), z = p.z - u * steady::sin(yaw) + v * steady::cos(yaw);
                    clear = f.inside(x, z) > 1.6 && f.path(x, z) > 1.8 && solids_away(x, z) > 1.5 && starts_away(x, z) > 1.5;
                    for (const auto& q : f.terraces) clear = clear && std::fabs(x * steady::cos(q.angle) + z * steady::sin(q.angle) - q.at) > 2.4;
                }
            if (!clear) continue;
            level(p.x, p.z, yaw, 4 * n - .6, 7.2, 1);
            for (int i = 0; i < n; ++i)
                for (int j = 0; j < 2; ++j) {
                    const double u = (i - (n - 1) / 2.0) * 7.9, v = (j - .5) * 7.5;
                    put(kFurrows, p.x + u * steady::cos(yaw) + v * steady::sin(yaw), p.z - u * steady::sin(yaw) + v * steady::cos(yaw), yaw, 1, .26, 0, 0, .62, .6, .55);
                    f.furrows.push_back({f.props.back().x, f.props.back().z});
                }
            return;
        }
    }
    void shed(FieldPoint p) {  // (two sides of one still stand, boards missing)
        const double yaw = turn(), grey = roll(.95, 1.15);
        auto in = [&](double u, double v) { return FieldPoint{p.x + u * steady::cos(yaw) + v * steady::sin(yaw), p.z - u * steady::sin(yaw) + v * steady::cos(yaw)}; };
        level(p.x, p.z, yaw, 2.6, 2.2, 2);
        for (int side = 0; side < 2; ++side) {
            const double t = yaw + (side ? kPi / 2 : 0);
            for (int i = 0, n = side ? 4 : 5; i < n; ++i) {
                if (rng.chance(16)) continue;
                const FieldPoint q = side ? in(-2.3, (i - 1.5) * .92 + .5) : in((i - 2) * .92, -1.8);
                const double c = grey * roll(.88, 1.08);
                put(kBoard, q.x, q.z, t, 1.15, roll(.05, .25), roll(-.05, .05), roll(-.08, .08), c * .82, c, c * 1.12);
            }
            const FieldPoint q = side ? in(-2.3, .5) : in(0, -1.8);
            solid(q.x, q.z, t, side ? 1.9 : 2.3, .15, 2);
        }
        put(kBasket, p.x, p.z, turn(), 1.1, .03);
        const FieldPoint h = in(.9, 0);
        put(kHay, h.x, h.z, turn(), .62, .04, 0, 0, .7, .65, .52);
        for (int i = 0; i < 3; ++i) put(kBoard, p.x + roll(-2.5, 3), p.z + roll(-2, 3), turn(), 1.1, .02, 0, 1.5, grey * .82, grey, grey * 1.12);
    }
    void spots(int n) {
        int order[] = {0, 1, 2, 3, 4, 5, 6};
        for (int i = 6; i > 0; --i) std::swap(order[i], order[rng.range(0, i)]);
        for (int i = 0; i < n; ++i) {
            FieldPoint p;
            switch (order[i % 7]) {
                case 0:  // haystacks
                    if (!spot(3.2, &p)) break;
                    for (int k = 0, m = rng.range(2, 4); k < m; ++k) {
                        const double t = k * 2.2 + i, x = p.x + (k ? 2.7 : 0) * steady::cos(t), z = p.z + (k ? 2.7 : 0) * steady::sin(t), c = roll(.72, .95);
                        put(kHay, x, z, turn(), roll(1.0, 1.5), .08, 0, 0, c, c * .93, c * .76);
                        solid(x, z, 0, 1.3, 1.3, 1);
                    }
                    break;
                case 1:
                    if (!spot(2.6, &p)) break;
                    camp(p.x, p.z);
                    put(kLogRot, p.x + 2.6, p.z, kPi / 2, .42, .1);
                    solid(p.x + 2.6, p.z, kPi / 2, 2.1, .25, .5);
                    break;
                case 2:  // what the ploughs turned up, in one heap
                    if (!spot(2.6, &p)) break;
                    put(kBoulder, p.x, p.z, turn(), roll(.75, .95), .75, 0, roll(1.0, 1.35));
                    solid(p.x, p.z, 0, 1.5, 1.5, 1.4);
                    stones(p.x, p.z, 2.8, 10);
                    break;
                case 3:
                    if (spot(3.2, &p)) shed(p);
                    break;
                case 4:  // a broken trunk, a branch of it beside it
                    if (!spot(2.6, &p)) break;
                    put(rng.chance(50) ? kSnag : kSnagRot, p.x, p.z, turn(), roll(.6, .8), .35);
                    solid(p.x, p.z, 0, .9, .9, 5);
                    put(kBranch, p.x + 2, p.z + 1.4, turn(), 1, .15);
                    break;
                case 5: {  // a tree felled and left
                    if (!spot(5.2, &p)) break;
                    const double yaw = turn();
                    level(p.x, p.z, yaw, 5, .8, 0);
                    put(kLog, p.x, p.z, yaw, 1, .28);
                    solid(p.x, p.z, yaw, 4.9, .5, 1.1);
                    break;
                }
                case 6:  // the chimney of a second house, all that is left of it
                    if (!spot(2.4, &p)) break;
                    put(kRoundHearth, p.x, p.z, turn(), 1, .25);
                    solid(p.x, p.z, 0, 1, 1, 6);
                    stones(p.x, p.z, 2.6, 7);
                    break;
            }
        }
    }
    void regrowth() {
        const int n = 6 + f.grown * 34 / 100;
        for (int i = 0, t = 0; i < n && t < 600; ++t) {
            const double a = turn(), d = roll(10, 58), x = d * steady::cos(a), z = d * steady::sin(a), in = f.inside(x, z);
            if (in < .8 || in > 5 + f.grown * .14 || f.path(x, z) < 2.4 || solids_away(x, z) < 1.6 || starts_away(x, z) < 3 || f.plot(x, z, .4)) continue;
            const int k = rng.range(0, 9);
            const double g = roll(.85, 1.05);
            if (k < 3) put(kYoungFir, x, z, turn(), roll(.5, 1), .08, 0, 0, g, g, g);
            else if (k < 5) put(kLowBush, x, z, turn(), roll(.35, .6), .08, 0, 0, .78 * g, .91 * g, .71 * g);
            else if (k < 7) put(kBush, x, z, turn(), roll(.35, .6), .08, 0, 0, .78 * g, .91 * g, .71 * g);
            else put(kSapling, x, z, turn(), roll(1, 1.8), .05, 0, 0, .8 * g, .95 * g, .7 * g);
            ++i;
        }
    }
};

}  // namespace

Layout make_field(const Settings& s) {
    Layout l;
    l.settings = s;
    auto field = std::make_shared<Field>();
    Field& f = *field;
    f.settings = s;
    Random shape(s, kStreamShape), ways(s, kStreamPaths), land(s, kStreamLand), starts(s, kStreamStarts), lines(s, kStreamHeights);
    auto roll = [](Random& r, double a, double b) { return a + (b - a) * r.range(0, 10000) / 10000; };
    f.key = (uint64_t)land.next() << 32;
    f.key |= land.next();
    const double size = s.duel ? 23 + shape.range(0, 2) : 25 + 2.1 * std::max(2, std::min(8, s.fighters)) + shape.range(-1, 2);
    const int n = shape.range(4, 7);
    const double turned = roll(shape, 0, 2 * kPi), along = roll(shape, 1.0, 1.22);
    for (int i = 0; i < n; ++i) {
        const double a = (i + roll(shape, -.16, .16)) * 2 * kPi / n, r = size * roll(shape, .93, 1.13) * (n == 4 ? 1.16 : 1.04);
        const double u = r * steady::cos(a) * along, v = r * steady::sin(a) / along, k = std::min(1.0, 57 / std::max(1.0, len(u, v)));
        f.corners.push_back({k * (u * steady::cos(turned) - v * steady::sin(turned)), k * (u * steady::sin(turned) + v * steady::cos(turned))});
    }
    f.centrepiece = shape.range(0, 4);
    f.forest = shape.range(0, 2);
    f.mood = shape.range(0, 3);
    f.grown = shape.range(0, 100);
    l.shape = kCentrepieces[f.centrepiece];

    auto edge = [&](double a) {
        double r = 5;
        while (f.inside(r * steady::sin(a), r * steady::cos(a)) > 0) r += .25;
        return r;
    };
    const double first = roll(ways, 0, 2 * kPi);
    const int gates = ways.range(2, 3);
    std::vector<double> gate_angles;
    for (int i = 0; i < gates; ++i) {
        const double a = first + i * 2 * kPi / gates + roll(ways, -.35, .35), r = edge(a), bend = roll(ways, -.3, .3);
        gate_angles.push_back(a);
        f.paths.push_back({{1.06 * r * steady::sin(a), 1.06 * r * steady::cos(a)}, {.62 * r * steady::sin(a + bend * .5), .62 * r * steady::cos(a + bend * .5)}, {.3 * r * steady::sin(a + bend), .3 * r * steady::cos(a + bend)}, {0, 0}});
    }
    const double middle = gate_angles[0] + kPi / gates + roll(ways, -.2, .2);  // (the centrepiece between two paths)
    if (size > 26) {
        const int steps = land.range(1, size > 34 ? 2 : 1);
        const double angle = roll(land, 0, 2 * kPi);
        for (int i = 0; i < steps; ++i) f.terraces.push_back({angle + i * kPi + roll(land, -.15, .15), roll(land, 15, std::min(22.0, size * .55)), (i ? -1 : 1) * roll(land, .55, .85)});
    }

    Builder b(l, f);
    {  // The starts: evenly along the fence, a few steps in
        std::vector<FieldPoint> line;
        for (int i = 0; i < 720; ++i) {
            const double a = i * kPi / 360;
            double r = edge(a);
            while (r > 3 && f.inside(r * steady::sin(a), r * steady::cos(a)) < 4.4) r -= .1;
            line.push_back({r * steady::sin(a), r * steady::cos(a)});
        }
        auto step = [&](size_t i) { const FieldPoint &p = line[i], &q = line[(i + 1) % line.size()]; return len(p.x - q.x, p.z - q.z); };
        double total = 0, run = 0;
        for (size_t i = 0; i < line.size(); ++i) total += step(i);
        const int count = total > 150 && !s.duel ? 10 : 8;
        double next = roll(starts, 0, total / count);
        for (size_t i = 0; i < line.size() && (int)b.keep.size() < count; ++i) {
            if (run >= next) {
                b.keep.push_back(line[i]);
                next += total / count;
            }
            run += step(i);
        }
        while ((int)b.keep.size() < count) b.keep.push_back(line.back());
    }
    switch (f.centrepiece) {
        case 0: b.farmhouse(middle); break;
        case 1: b.old_tree(middle); break;
        case 2: b.ruin(middle); break;
        case 3: b.dry_pond(middle); break;
        default: b.fallen_giant(middle); break;
    }
    if (size > 26) b.furrows();
    b.spots(s.duel ? 2 : 2 + (int)(size / 9));
    b.before_fences = l.solids.size();

    // Fences: along the terraces, across them, and round it all
    auto across = [&](double angle, double at) {
        const double nx = steady::cos(angle), nz = steady::sin(angle);
        auto on = [&](double t) { return FieldPoint{nx * at - nz * t, nz * at + nx * t}; };
        double lo = 0, hi = 0;
        while (f.inside(on(lo).x, on(lo).z) > 0 && lo > -70) lo -= .5;
        while (f.inside(on(hi).x, on(hi).z) > 0 && hi < 70) hi += .5;
        if (hi - lo < 14) return;
        const int ways_through = hi - lo > 34 ? 2 : 1;  // (besides the paths', wherever they are)
        double from = lo;
        for (int i = 0; i <= ways_through; ++i) {
            const double share = (hi - lo) / ways_through, to = i == ways_through ? hi : lo + share * (i + roll(lines, .25, .75));
            if (to - 2.6 - from > 3) b.fence(on(from), on(i == ways_through ? to : to - 2.6), 16, false);
            from = to + 2.6;
        }
    };
    for (const auto& t : f.terraces) across(t.angle, t.at - 1.3);
    const double base = f.terraces.empty() ? roll(lines, 0, 3) : f.terraces[0].angle + kPi / 2;
    for (int side : {-1, 1})
        if (size > 30 || side == 1) across(base, side * roll(lines, 12, std::min(20.0, size * .5)));
    for (size_t i = 0; i < f.corners.size(); ++i) b.fence(f.corners[i], f.corners[(i + 1) % f.corners.size()], 14, true);
    b.before_fences = l.solids.size();
    b.regrowth();
    b.finish();

    l.field = field;
    double far = 0;
    for (FieldPoint p : f.corners) far = std::max(far, len(p.x, p.z));
    l.radius = (int)(far * 100);
    l.rim.resize(72);
    for (int i = 0; i < 72; ++i) l.rim[i] = (int)(edge(kPi / 2 - i * kPi / 36) * 100);
    l.height.resize(kSide * kSide);
    l.ground.resize(kSide * kSide);
    for (int z = -kHalf; z <= kHalf; ++z)
        for (int x = -kHalf; x <= kHalf; ++x) {
            const int i = at(x, z);
            l.height[i] = (int)std::lround(f.height(x, z) * 100);
            l.ground[i] = f.inside(x, z) < .4 ? kOutside : f.path(x, z) < 1.4 ? kPath : kOpen;
        }
    for (int z = -kHalf; z < kHalf; ++z)
        for (int x = -kHalf; x < kHalf; ++x) {
            const int a = at(x, z), c[] = {a, a + 1, a + kSide, a + kSide + 1};
            auto diff = [&](int i, int j) { return std::abs(l.height[c[i]] - l.height[c[j]]); };
            const int dx = std::max(diff(0, 1), diff(2, 3)), dz = std::max(diff(0, 2), diff(1, 3));
            if (dx * dx + dz * dz <= 80 * 80) continue;  // (a bank of 70 cm is no hindrance)
            for (int i : c)
                if (l.ground[i] != kOutside) l.ground[i] = kLedge;
        }
    auto start = [&](double x, double z) {
        const int yaw = (int)std::lround(steady::atan2(-x, -z) * 180 / kPi);
        return Start{(int)std::lround(x * 100), (int)std::lround(f.ground(x, z) * 100), (int)std::lround(z * 100), (yaw + 360) % 360};
    };
    for (FieldPoint p : b.keep) l.starts.push_back(start(p.x, p.z));
    l.centre_y = (int)std::lround(f.ground(0, 0) * 100);
    b.before_fences = l.solids.size();
    double best = 1e9;  // the duel: two ends of a line through the middle, level with each other and clear
    for (int i = 0; i < 90; ++i) {
        const double a = i * kPi / 90, x = 8 * steady::sin(a), z = 8 * steady::cos(a);
        const double clear = std::min(b.solids_away(x, z), b.solids_away(-x, -z)), tilt = std::fabs(f.ground(x, z) - f.ground(-x, -z));
        const double cost = 4 * std::max(0.0, 1.6 - clear) + 2 * tilt;
        if (cost < best) {
            best = cost;
            l.duel[0] = start(x, z);
            l.duel[1] = start(-x, -z);
        }
    }
    // More starts, anywhere it is open and level: no two matches begin at the same places
    for (int tries = 0; tries < 600 && l.inner.size() < 10; ++tries) {
        const double a = roll(starts, 0, 2 * kPi), r = 7 + roll(starts, 0, 1) * std::max(0.0, edge(a) - 12), x = r * steady::sin(a), z = r * steady::cos(a);
        if (f.inside(x, z) < 5 || b.solids_away(x, z) < 1.8 || b.starts_away(x, z) < 5) continue;
        bool level_there = true;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx)
                level_there &= l.ground[at((int)std::lround(x) + dx, (int)std::lround(z) + dz)] != kLedge && std::fabs(f.ground(x + dx, z + dz) - f.ground(x, z)) < .45;
        if (!level_there) continue;
        b.keep.push_back({x, z});  // (starts_away minds it from now on)
        l.inner.push_back(start(x, z));
    }
    return l;
}

Report check_field(const Layout& l) {
    Report r;
    const Field& f = *l.field;
    auto fail = [&](const std::string& why) { r.problems.push_back(why); };
    auto box = [&](const Solid& s, double x, double z) {
        const double a = s.yaw_deg * kPi / 180, c = steady::cos(a), q = steady::sin(a), dx = x - s.x / 100.0, dz = z - s.z / 100.0;
        return len(std::max(0.0, std::fabs(dx * c - dz * q) - s.half_w / 100.0), std::max(0.0, std::fabs(dx * q + dz * c) - s.half_d / 100.0));
    };
    std::vector<uint8_t> open(kSide * kSide);
    std::vector<int> cost(kSide * kSide, -1);
    int free = 0;
    for (int z = -kHalf + 1; z < kHalf; ++z)
        for (int x = -kHalf + 1; x < kHalf; ++x) {
            const int i = at(x, z);
            bool ok = l.ground[i] != kOutside && l.ground[i] != kLedge && f.inside(x, z) > .8;
            for (size_t k = 0; ok && k < l.solids.size(); ++k) ok = box(l.solids[k], x, z) > .45;
            open[i] = ok;
            free += ok;
        }
    // Ways from the middle, a metre at a time, never squeezing past a corner
    using Entry = std::pair<int, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> queue;
    const int middle = at(0, 0);
    if (!open[middle]) fail("The middle cannot be stood on");
    queue.push({0, middle});
    cost[middle] = 0;
    int reached = 0;
    while (!queue.empty()) {
        const Entry e = queue.top();
        const int c = e.first, i = e.second;
        queue.pop();
        if (cost[i] != c) continue;
        ++reached;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                const int j = i + dz * kSide + dx;
                if (j == i || !open[j] || (dx && dz && (!open[i + dx] || !open[i + dz * kSide]))) continue;
                const int next = c + (dx && dz ? 141 : 100);
                if (cost[j] < 0 || next < cost[j]) {
                    cost[j] = next;
                    queue.push({next, j});
                }
            }
    }
    if (reached < free * 97 / 100) fail("Only " + std::to_string(reached) + " of " + std::to_string(free) + " open metres can be reached");
    auto spot = [&](const Start& p, const std::string& name) {
        const int way = cost[at((int)std::lround(p.x / 100.0), (int)std::lround(p.z / 100.0))];
        if (way < 0) fail(name + " has no way to the middle");
        for (const Solid& s : l.solids)
            if (box(s, p.x / 100.0, p.z / 100.0) < .9) {
                fail(name + " stands in something");
                break;
            }
        return way;
    };
    int lo = 1 << 30, hi = 0;
    for (size_t i = 0; i < l.starts.size(); ++i) {
        const int way = spot(l.starts[i], "Start " + std::to_string(i + 1));
        lo = std::min(lo, way);
        hi = std::max(hi, way);
        for (size_t j = 0; j < i; ++j) {
            const double d = len(l.starts[i].x - l.starts[j].x, l.starts[i].z - l.starts[j].z);
            if (d < 1150) fail("Starts " + std::to_string(j + 1) + " and " + std::to_string(i + 1) + " only " + std::to_string((int)d) + " cm apart");
        }
    }
    for (const Start& p : l.duel) spot(p, "A duel start");
    for (const Start& p : l.inner) spot(p, "An inner start");
    if (std::abs(l.duel[0].y - l.duel[1].y) > 60) fail("The duel starts are not level");
    r.score = std::max(0, 100 - (hi > 0 ? 60 * (hi - lo) / hi : 60) - (l.solids.size() < 8 ? 20 : 0));
    r.ok = r.problems.empty();
    return r;
}

}  // namespace mapgen
