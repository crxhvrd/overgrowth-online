// What somebody built on a landscape, long ago or not so long. One wonder to a map, as big as the land itself, seen over the trees
// from the path; two to four places one comes to on the way: a ruined hall, a gateway the path goes through, a farm, a hamlet.
// Put down before anything grows (populate), so the wood keeps off them. All of it the game's own pieces at their own size.
#include "land.h"
#include <cstring>

namespace land {
namespace {
Model piece(const char* file, float x, float y, float z, int tris, float cx, float cz) { return {file, z, y, tris, 0, 0, x, cx, cz}; }
#define CRETE "Crete/"
#define RUIN "Buildings/Ruins/mysterious/"
#define HUT "Buildings/rabbit_village/rabbit_hut_"
#define CAMP "Environment/camp/"
// Stock boxes in local X, Y, Z, triangles, X/Z of the lowest vertex (test/wonder_assets.py)
const Model hexTall = piece(CRETE "hex_crete_tall.xml", 10.229f, 33.288f, 8.859f, 326, -.1988f, .4547f), hexWaist = piece(CRETE "hex_crete_hourglass.xml", 10.253f, 22.276f, 8.880f, 922, -.2452f, .4904f),
            hexHalf = piece(CRETE "hex_crete_half.xml", 7.514f, 15.749f, 8.863f, 1156, .2532f, .4912f), hexSlope = piece(CRETE "hex_crete_slope.xml", 10.227f, 17.481f, 8.857f, 46, .2481f, .4952f),
            hexChipped = piece(CRETE "hex_crete_chipped.xml", 10.227f, 21.251f, 8.857f, 754, .4489f, -.0105f), hexCorner = piece(CRETE "hex_crete_corner.xml", 7.279f, 10.609f, 8.858f, 592, .2090f, -.0192f),
            hexChunk = piece(CRETE "hex_crete_chunk.xml", 5.608f, 6.353f, 5.417f, 808, .2605f, .2261f), hexBoulder = piece(CRETE "hex_crete_boulder.xml", 4.482f, 4.701f, 4.186f, 242, .1218f, .1086f),
            hexRubble = piece(CRETE "hex_crete_rubble.xml", 15.313f, 3.369f, 15.536f, 2700, -.4575f, -.3395f);
const Model ball = piece(CRETE "sphere_crete_whole.xml", 24.613f, 24.613f, 24.613f, 1160, 0, 0), ballHalf = piece(CRETE "sphere_crete_half.xml", 17.935f, 24.197f, 24.474f, 886, .0823f, .0153f),
            ballOpen = piece(CRETE "sphere_crete_chipped.xml", 24.613f, 20.063f, 24.613f, 1120, 0, 0), ballThird = piece(CRETE "sphere_crete_third.xml", 14.891f, 22.142f, 20.983f, 890, .1635f, 0),
            ballShard = piece(CRETE "sphere_crete_shard.xml", 11.490f, 17.389f, 18.884f, 1362, .1858f, -.1442f), ballChunk = piece(CRETE "sphere_crete_chunk.xml", 6.689f, 14.991f, 11.740f, 650, .1347f, .0701f),
            ballRubble = piece(CRETE "sphere_crete_rubble.xml", 20.551f, 3.960f, 19.987f, 2804, .4871f, .2229f);
const Model slabSharp = piece(CRETE "sharp_coastal_crete.xml", 10.865f, 84.201f, 6.787f, 410, .1178f, .2731f), slab = piece(CRETE "section_coastal_crete.xml", 10.291f, 82.763f, 4.738f, 418, .1977f, .2121f),
            slabShard = piece(CRETE "shard_coastal_crete.xml", 1.855f, 11.317f, 4.020f, 202, .0061f, .1631f);
const Model robed = piece("Environment/Statues/RobedStatue.xml", 3.788f, 11.663f, 5.093f, 753, .4521f, -.1690f);
const Model wallWhole = piece(RUIN "ruin_wall.xml", 5.992f, 6.000f, 1.868f, 132, -.5f, -.5f), wallHalf = piece(RUIN "ruin_wall_half.xml", 4.734f, 5.999f, 1.868f, 190, -.4516f, .0527f),
            wallBase = piece(RUIN "ruin_wall_base.xml", 4.878f, 3.730f, 1.869f, 248, -.4964f, .0557f), arch = piece(RUIN "ruin_arch.xml", 3.945f, 4.604f, 1.096f, 196, -.4182f, -.1520f),
            pillar = piece(RUIN "ruin_pillar.xml", 1.624f, 6.314f, 2.245f, 264, .4959f, -.5f), pillarBase = piece(RUIN "ruin_pillar_base.xml", 1.626f, 3.690f, 2.252f, 136, -.5f, -.0114f),
            pillarTop = piece(RUIN "ruin_pillar_top.xml", 1.054f, 2.637f, 1.908f, 290, .3036f, -.4187f), highPillar = piece(RUIN "tall_ruin_pillar.xml", 2.358f, 13.349f, 5.952f, 256, -.1750f, -.4844f),
            highWall = piece(RUIN "tall_ruin_wall.xml", 7.533f, 13.387f, 2.831f, 330, -.2933f, -.4088f), relief = piece(RUIN "ruin_relief.xml", 1.051f, 4.552f, .875f, 100, -.2736f, .1037f),
            paving = piece(RUIN "ruin_floor.xml", 8.388f, 1.753f, 7.909f, 180, -.4549f, .0028f), block = piece(RUIN "ruin_block.xml", 1.826f, 1.485f, 1.436f, 44, -.3986f, .3509f),
            brick = piece(RUIN "ruin_brick.xml", .636f, .504f, .498f, 44, -.3762f, .3638f);
const Model hut = piece(HUT "whole.xml", 12.791f, 4.081f, 11.262f, 720, .0669f, .4423f), hutWalls = piece(HUT "walls.xml", 14.096f, 2.708f, 12.584f, 242, -.0568f, .3043f), hearth = piece(HUT "square_hearth.xml", 2.826f, 6.760f, 2.895f, 176, -.0571f, -.5f);
const Model rails = piece("Environment/Farm/FenceSystem_Corner_01.xml", 2.617f, 1.181f, .213f, 286, .4114f, -.2013f), halfRails = piece("Environment/Farm/FenceSystem_Corner_02.xml", 2.576f, 1.181f, .212f, 150, .4289f, -.2032f),
            hay = piece("Environment/Farm/HayStack_01.xml", 2.830f, .850f, 2.810f, 360, 0, 0);
const Model firePit = piece(CAMP "fire_pit.xml", 1.016f, .203f, 1.054f, 631, -.4121f, .2692f), fireWood = piece(CAMP "fire_wood.xml", .587f, .261f, .493f, 456, -.0493f, -.4541f), tripod = piece(CAMP "cook_tripod.xml", .639f, 1.078f, .686f, 228, .1744f, -.4784f),
            woodPile = piece(CAMP "wood_pile.xml", .307f, .178f, .606f, 518, -.0772f, -.1857f), basket = piece("Environment/baskets/basket_tall_dirty.xml", .57f, .61f, .54f, 320, 0, 0);

struct Builder {
    Land& l;
    Random rng;
    struct Taken { float x, z, r; };
    vector<Taken> taken;
    explicit Builder(Land& land) : l(land), rng({land.seed}, mapgen::kStreamPlaces) {}

    float angle() { return roll(rng, -3.14159f, 3.14159f); }
    float side() { return rng.chance(50) ? 1.f : -1.f; }

    // The lowest and the highest ground under a box
    void under(const Model& m, float x, float z, float yaw, float scale, float& lo, float& hi) const {
        const float cs = steady::cos(yaw), sn = steady::sin(yaw), a = .5f * m.depth * scale, b = .5f * m.width * scale;
        lo = 1e9f, hi = -1e9f;
        for (int i = -2; i <= 2; ++i)
            for (int j = -2; j <= 2; ++j) {
                const float u = a * i / 2, v = b * j / 2, y = l.height(x + u * cs + v * sn, z - u * sn + v * cs);
                lo = min(lo, y), hi = max(hi, y);
            }
    }
    // Stands `deep` metres in the lowest ground under it. `lean` tips it about its local X, `roll_` about its local Z.
    // `top`: how far its upper side comes over the highest ground, for what one walks on (then `deep` doesn't count)
    bool set(const Model& m, float x, float z, float yaw, float scale = 1, float deep = .2f, float lean = 0, float roll_ = 0, float top = -1, float light = 1) {
        float lo, hi;
        under(m, x, z, yaw, scale, lo, hi);
        const float h = m.height * scale, a = .5f * m.depth * scale, b = .5f * m.width * scale;
        const float y0 = steady::sin(yaw / 2), y1 = steady::cos(yaw / 2), l0 = steady::sin(lean / 2), l1 = steady::cos(lean / 2), r0 = steady::sin(roll_ / 2), r1 = steady::cos(roll_ / 2);
        // yaw * lean * roll
        const float px = y1 * l0, py = y0 * l1, pz = -y0 * l0, pw = y1 * l1;
        Prop p{&m, {x, 0, z}, {scale, scale, scale}, px * r1 + py * r0, py * r1 - px * r0, pz * r1 + pw * r0, pw * r1 - pz * r0, light * roll(rng, .9f, 1.02f), len(a, b), Soil};
        float bottom = 1e9f;
        for (int k = 0; k < 8; ++k) bottom = min(bottom, p.local(k & 1 ? .5f : -.5f, k & 2 ? .5f : -.5f, k & 4 ? .5f : -.5f).y);
        const Point low = p.local(m.contactX, -.5f, m.contactZ);
        p.centre.y = top >= 0 ? hi + top - .5f * h : lo - deep - max(bottom, low.y - .02f * h);
        // (the check wants its lowest vertex in the ground, its middle not buried)
        const Point foot = p.local(m.contactX, -.5f, m.contactZ), mid = p.local(0, -.5f, 0);
        const float over = foot.y - l.height(foot.x, foot.z);
        if (over > -.05f) p.centre.y -= over + .05f;
        if (l.height(mid.x, mid.z) - p.local(0, -.5f, 0).y > .3f + 1.1f * h) return false;
        const Point base = p.local(0, -.5f, 0);
        for (auto& o : l.route.clearings)
            if (len(o.centre.x - base.x, o.centre.z - base.z) < p.radius + o.radius + .15f) return false;
        if (toPath(base.x, base.z) < p.radius + 3 || toPath(x, z) < p.radius + 2.7f) return false;
        l.props.push_back(p);
        return true;
    }
    // Nothing grows here
    void clear(float x, float z, float radius, bool solid = false) {
        const int r = int(radius + 2);
        for (int v = grid(z) - r; v <= grid(z) + r; ++v)
            for (int u = grid(x) - r; u <= grid(x) + r; ++u) {
                const float d = len(u - x, v - z);
                if (d > radius || max(std::abs(u), std::abs(v)) >= H - 1) continue;
                auto& c = l.cells[at(u, v)];
                c.reserved = true;
                c.trunk = c.trunk || solid;
                c.forest *= smooth(.55f * radius, radius, d);
            }
    }
    void wear(float x, float z, float radius, float strength) {
        const int r = int(radius + 2);
        for (int v = grid(z) - r; v <= grid(z) + r; ++v)
            for (int u = grid(x) - r; u <= grid(x) + r; ++u) {
                auto& c = l.cells[at(u, v)];
                const float d = len(u - x, v - z) + .8f * noise(float(u), float(v), 3, l.key + 71);
                c.wear = max(c.wear, strength * (1 - smooth(.55f * radius, radius, d)));
            }
    }
    // A thin trail from the path, worn by those who came to look
    void trail(float x, float z, float stop) {
        const Point p = l.route.path[l.cell(grid(x), grid(z)).step];
        const float d = len(x - p.x, z - p.z), nx = -(z - p.z) / max(.1f, d), nz = (x - p.x) / max(.1f, d), bend = roll(rng, -.13f, .13f) * d;
        for (float t = 0; t < d - stop; t += .5f) {
            const float k = t / d, off = bend * 4 * k * (1 - k) + .7f * noise(t, x, 7, l.key + 72);
            const float u = p.x + (x - p.x) * k + nx * off, v = p.z + (z - p.z) * k + nz * off;
            auto& c = l.cell(grid(u), grid(v));
            if (c.bank < 1 || c.brook < .5f) continue;
            wear(u, v, 1.25f, .62f);
            for (int a = -2; a <= 2; ++a)
                for (int b = -2; b <= 2; ++b) l.cells[at(grid(u) + a, grid(v) + b)].reserved = true;
        }
    }
    float toPath(float x, float z, int from = 0, int to = 1 << 30) const {
        float d = 1e9f;
        for (int i = max(0, from); i < min(int(l.route.path.size()), to); ++i) d = min(d, sq(l.route.path[i].x - x) + sq(l.route.path[i].z - z));
        return std::sqrt(d);
    }
    // Free, dry and level enough for something `room` metres across its middle
    bool fits(float x, float z, float room, float steep, float apart) const {
        if (max(std::abs(x), std::abs(z)) > wall - 6 - room) return false;
        for (auto& t : taken)
            if (len(x - t.x, z - t.z) < apart + t.r + room) return false;
        for (int u = -int(room); u <= int(room); u += 2)
            for (int v = -int(room); v <= int(room); v += 2) {
                if (u * u + v * v > room * room) continue;
                auto& c = l.cell(grid(x) + u, grid(z) + v);
                if (c.blocked || c.rock > .1f || c.reserved || c.bank < 2.5f || c.brook < 1.5f || c.opening < 1) return false;
            }
        float lo = 1e9f, hi = -1e9f;
        for (int k = 0; k < 8; ++k) {
            const float y = l.height(x + .8f * room * steady::cos(k * .7854f), z + .8f * room * steady::sin(k * .7854f));
            lo = min(lo, y), hi = max(hi, y);
        }
        return hi - lo < steep * 1.6f * room;
    }
    // Of a hundred looks from the path, how many see something this high there (over the land, and the trees on it)
    int seen(float x, float z, float top) const {
        int n = 0;
        const int S = int(l.route.path.size());
        for (int k = 0; k < 100; ++k) {
            const Point e = l.route.path[k * (S - 1) / 99];
            const float d = len(e.x - x, e.z - z);
            if (d < 45 || d > 420) continue;
            bool clearView = true;
            for (float t = 14; t < d - 12 && clearView; t += 9) {
                const float k2 = t / d, u = mix(e.x, x, k2), v = mix(e.z, z, k2), y = mix(e.y + 1.7f, top, k2);
                auto& c = l.cell(grid(u), grid(v));
                clearView = c.y + (c.forest > .45f ? 11.f : 0) + c.rock < y;
            }
            n += clearView;
        }
        return n;
    }

    void wonder() {
        enum { Ball, Broken, Columns, Slabs, Robed, Kinds_ };
        static const char* const names[] = {"The Sphere", "The Broken Sphere", "The Columns", "The Leaning Slabs", "The Robed One"};
        const int kind = rng.range(0, Kinds_ - 1);
        const float room[] = {14, 25, 20, 13, 9}, tall[] = {17, 21, 27, 45, 11};
        Point best{};
        float score = -1e6f;
        for (int j = 0; j < 2600; ++j) {
            const float x = roll(rng, -350, 350), z = roll(rng, -350, 350);
            if (!fits(x, z, room[kind], kind == Ball || kind == Slabs ? .55f : .4f, 0)) continue;
            const float d = toPath(x, z);
            if (d < room[kind] + 5 || d > 130) continue;
            const float y = l.height(x, z), rise = 4 * y - l.height(x + 25, z) - l.height(x - 25, z) - l.height(x, z + 25) - l.height(x, z - 25);
            const float fit = 1.1f * min(60, seen(x, z, y + tall[kind])) + .7f * std::clamp(rise, -8.f, 14.f) - .1f * std::abs(d - 55) + roll(rng, 0, 6);
            if (fit > score) score = fit, best = {x, y, z};
        }
        if (score < -1e5f) return;
        const float x = best.x, z = best.z, a = angle();
        auto out = [&](float dir, float far) { return Point{x + far * steady::cos(dir), 0, z - far * steady::sin(dir)}; };
        clear(x, z, room[kind] + 2);
        l.landmarks.push_back({names[kind], best});
        taken.push_back({x, z, room[kind]});
        Point p;
        switch (kind) {
            case Ball:  // whole, a third of it in the ground, as it came to rest
                set(rng.chance(35) ? ballOpen : ball, x, z, a, 1, roll(rng, 5, 8.5f), roll(rng, -.25f, .25f), roll(rng, -.25f, .25f));
                for (int k = 0; k < 4; ++k) p = out(a + 1.5f * k, roll(rng, 14, 17)), set(k % 2 ? hexBoulder : hexChunk, p.x, p.z, angle(), roll(rng, .28f, .6f), .5f, roll(rng, -.5f, .5f));
                break;
            case Broken:
                set(ballHalf, x, z, a, 1, 4.5f, 0, roll(rng, -.2f, .2f));
                p = out(a + .5f, 17), set(ballShard, p.x, p.z, a + 2.2f, 1, 3, roll(rng, -.3f, .3f), .35f);
                p = out(a - 1.1f, 19), set(ballChunk, p.x, p.z, a - .8f, 1, 2.6f, .3f, roll(rng, -.4f, .4f));
                p = out(a + .1f, 8), set(ballRubble, p.x, p.z, angle(), .8f, 1.3f);
                if (rng.chance(60)) p = out(a + 3.4f, 21), set(ballThird, p.x, p.z, a + 3.6f, .6f, 3, 0, -.5f);
                break;
            case Columns: {  // six-sided, standing close as basalt does, the outer ones broken lower
                const Model* ring[] = {&hexWaist, &hexChipped, &hexSlope, &hexHalf, &hexCorner, &hexSlope};
                for (int k = 5; k > 0; --k) std::swap(ring[k], ring[rng.range(0, k)]);
                set(hexTall, x, z, 0, 1, 3);
                const int around = rng.range(4, 6);
                for (int k = 0; k < around; ++k) p = out(.5236f + 1.0472f * k, 9.1f), set(*ring[k], p.x, p.z, 0, 1, roll(rng, 2, 7));
                for (int k = 0; k < 3; ++k) p = out(a + 2.1f * k, roll(rng, 15.5f, 18)), set(k == 1 ? hexRubble : hexChunk, p.x, p.z, angle(), k == 1 ? .42f : roll(rng, .5f, .9f), .7f, k == 1 ? 0 : roll(rng, -.6f, .6f));
                break;
            }
            case Slabs:  // most of their length is in the ground
                set(slabSharp, x, z, a, .85f, 24, roll(rng, .1f, .2f) * side(), roll(rng, -.1f, .1f));
                p = out(a + 1.7f, 8), set(slab, p.x, p.z, a + roll(rng, -.4f, .4f), .75f, 32, roll(rng, .12f, .26f) * side(), 0);
                p = out(a - 1.4f, 9), set(slabShard, p.x, p.z, angle(), 1.4f, 3, .3f);
                p = out(a + .4f, 10), set(slabShard, p.x, p.z, angle(), 1.1f, 1, 1.3f);
                break;
            case Robed: {
                const Point q = l.route.path[l.cell(grid(x), grid(z)).step];
                const float yaw = steady::atan2(q.x - x, q.z - z);
                set(robed, x, z, yaw, 1, .5f);
                for (int s : {-1, 1}) {
                    const float u = s * 5.5f, v = 3;
                    set(s < 0 ? pillar : pillarBase, x + u * steady::cos(yaw) + v * steady::sin(yaw), z - u * steady::sin(yaw) + v * steady::cos(yaw), yaw, 1, .4f);
                }
                for (int k = 0; k < 6; ++k) p = out(angle(), roll(rng, 5, 8)), set(k % 2 ? brick : block, p.x, p.z, angle(), roll(rng, .7f, 1), .25f, roll(rng, -.3f, .3f));
                break;
            }
        }
        wear(x, z, room[kind], .3f);
        trail(x, z, room[kind] - 1);
    }

    // Local to world: `u` to the right, `v` forward (the way `yaw` faces)
    struct Frame {
        float x, z, yaw;
        Point at(float u, float v) const { return {x + u * steady::cos(yaw) + v * steady::sin(yaw), 0, z - u * steady::sin(yaw) + v * steady::cos(yaw)}; }
    };

    void hall(const Frame& f) {
        auto put = [&](const Model& m, float u, float v, float turn, float deep = .35f, float lean = 0, float roll_ = 0) { const Point p = f.at(u, v); set(m, p.x, p.z, f.yaw + turn, 1, deep, lean, roll_); };
        const float flip = side(), quarter = 1.570796f;
        for (int s : {-1, 1}) {
            const Point p = f.at(s * 4.25f, 0);
            float lo, hi;
            under(paving, p.x, p.z, f.yaw, 1, lo, hi);
            if (hi - lo < 1.35f) set(paving, p.x, p.z, f.yaw, 1, 0, 0, 0, .16f);
        }
        const Model* walls[] = {&wallWhole, &wallHalf, &wallBase, &wallBase, &wallHalf};
        for (int k = 4; k > 0; --k) std::swap(walls[k], walls[rng.range(0, k)]);
        put(*walls[0], -5.8f * flip, -5.4f, 0);
        put(*walls[1], .2f * flip, -5.4f, 0);
        if (rng.chance(65)) put(*walls[2], 6 * flip, -5.4f, 0);
        put(*walls[3], -10 * flip, -1.8f, quarter);
        if (rng.chance(55)) put(*walls[4], 10 * flip, -1.5f, quarter);
        put(arch, 0, 5.6f, 0, .3f);
        put(pillar, -4.6f * flip, 5.5f, 0);
        put(rng.chance(50) ? pillar : pillarBase, 4.6f * flip, 5.5f, 0);
        if (rng.chance(60)) put(pillarBase, 9.6f * flip, 5.2f, 0);
        put(pillarTop, roll(rng, 5, 8) * flip, 8.2f, roll(rng, -1, 1), .3f, 1.5f);
        if (rng.chance(50)) put(relief, -8.4f * flip, 4.6f, roll(rng, -.5f, .5f), .3f, roll(rng, -.1f, .1f));
        for (int k = 0; k < 9; ++k) put(k % 3 ? brick : block, roll(rng, -10, 10), roll(rng, 0, 1) > .5f ? roll(rng, -8.5f, -6.8f) : roll(rng, 6.8f, 9), angle(), .2f, roll(rng, -.4f, .4f));
    }
    void gateway(const Frame& f) {  // `f` stands on the path and looks along it
        const float wide = 6.2f, flip = side();
        auto put = [&](const Model& m, float u, float v, float turn, float deep = .5f, float lean = 0, float roll_ = 0) { const Point p = f.at(u, v); set(m, p.x, p.z, f.yaw + turn, 1, deep, lean, roll_); };
        put(highPillar, -wide * flip, 0, 0, .8f);
        put(rng.chance(55) ? highPillar : pillarBase, wide * flip, 0, 0, .6f);
        put(rng.chance(50) ? highWall : wallWhole, -(wide + 5.6f) * flip, 0, 0, .7f);
        put(rng.chance(50) ? wallHalf : wallBase, (wide + 4.2f) * flip, 0, 0);
        if (rng.chance(60)) put(wallBase, -(wide + 11.5f) * flip, .3f, .1f, .8f);
        for (int k = 0; k < 6; ++k) put(k % 2 ? brick : block, (wide + roll(rng, 0, 7)) * side(), roll(rng, 2.2f, 5) * side(), angle(), .2f, roll(rng, -.4f, .4f));
    }
    void farm(const Frame& f, bool lived) {
        auto put = [&](const Model& m, float u, float v, float turn, float scale = 1, float deep = .12f) { const Point p = f.at(u, v); return set(m, p.x, p.z, f.yaw + turn, scale, deep); };
        if (lived) put(hut, 0, 0, 0, 1, .3f);
        else put(hutWalls, 0, 0, 0, 1, .3f), put(hearth, 0, -2.4f, 0, 1, .25f);
        const float flip = side();
        put(hay, 9.6f * flip, 2.5f, angle(), roll(rng, .9f, 1.15f), .15f);
        if (rng.chance(60)) put(hay, 11.5f * flip, 5, angle(), roll(rng, .75f, 1), .15f);
        put(woodPile, -4.4f * flip, 7.3f, .2f, 2.2f, .04f);
        put(basket, -3.4f * flip, 7.2f, angle(), 1.1f, .04f);
        for (int k = 0; k < 12; ++k) {  // a yard's fence, with gaps
            const float t = (k - 5.5f) * 2.45f;
            if (rng.chance(24) || std::abs(t) < 2.6f) continue;
            put(rng.chance(60) ? rails : halfRails, t, 12.2f, 0, 1, .14f);
        }
        for (int s : {-1, 1})
            for (int k = 0; k < 4; ++k)
                if (!rng.chance(35)) put(rng.chance(60) ? rails : halfRails, s * 14.8f, 10.8f - 2.45f * k, 1.5708f, 1, .14f);
        const Point y = f.at(0, 8.5f);
        wear(y.x, y.z, 5, .75f);
    }
    void hamlet(const Frame& f) {  // three huts round a fire
        auto put = [&](const Model& m, float u, float v, float turn, float scale = 1, float deep = .12f) { const Point p = f.at(u, v); return set(m, p.x, p.z, f.yaw + turn, scale, deep); };
        const float first = roll(rng, -.35f, .35f);
        for (int k = 0; k < 3; ++k) {
            const float t = first + 3.14159f + (k - 1) * 1.75f, r = 13.2f;  // (open towards the path)
            put(k == 1 && rng.chance(35) ? hutWalls : hut, r * steady::sin(t), r * steady::cos(t), t + 3.14159f, 1, .3f);
        }
        put(firePit, 0, 0, 0, 1.5f, .04f), put(fireWood, 0, 0, .4f, 1.4f, .02f), put(tripod, 0, 0, 0, 1.7f, .05f);
        put(hay, 9.5f * side(), 7, angle(), 1, .15f);
        for (int k = 0; k < 3; ++k) put(k == 1 ? woodPile : basket, roll(rng, -4.5f, 4.5f), roll(rng, -4.5f, -2.5f), angle(), k == 1 ? 2.2f : 1.1f, .04f);
        const Point y = f.at(0, 0);
        wear(y.x, y.z, 8, .7f);
    }

    void visit() {
        enum { Hall, Gateway, Farm, Hamlet, All };
        static const char* const names[] = {"Ruined hall", "Old gateway", "Farm", "Hamlet"};
        int order[] = {Hall, Gateway, Farm, Hamlet};
        for (int k = All - 1; k > 0; --k) std::swap(order[k], order[rng.range(0, k)]);
        const int count = rng.range(2, 3);
        const int S = int(l.route.path.size());
        for (int k = 0, made = 0; k < All && made < count; ++k) {
            const int kind = order[k];
            const float room[] = {13.5f, 18, 17, 22}, steep[] = {.13f, .16f, .12f, .11f};
            Frame best{};
            float score = -1e6f;
            for (int j = 0; j < 1500; ++j) {
                const int at_ = rng.range(45, S - 46);
                const Point p = l.route.path[at_], q = l.route.path[at_ + 3], o = l.route.path[at_ - 3];
                const float d = max(.1f, len(q.x - o.x, q.z - o.z)), hx = (q.x - o.x) / d, hz = (q.z - o.z) / d;
                Frame f;
                float fit = roll(rng);
                if (kind == Gateway) {
                    f = {p.x, p.z, steady::atan2(hx, hz)};
                    auto& c = l.cell(grid(p.x), grid(p.z));
                    // (straight there, nothing else about, no other part of the path near its walls)
                    const Point far = l.route.path[at_ + 14], back = l.route.path[at_ - 14];
                    if (c.bank < 12 || c.brook < 8 || c.opening < 14 || len(far.x - p.x - 14 * hx, far.z - p.z - 14 * hz) > 2.6f || len(back.x - p.x + 14 * hx, back.z - p.z + 14 * hz) > 2.6f) continue;
                    if (max(std::abs(p.x), std::abs(p.z)) > wall - 26 || toPath(p.x, p.z, 0, at_ - 45) < 26 || toPath(p.x, p.z, at_ + 45) < 26) continue;
                    bool good = true;
                    for (auto& t : taken) good = good && len(p.x - t.x, p.z - t.z) > 60 + t.r;
                    for (int u = -18; u <= 18 && good; u += 2) {
                        const Point g = f.at(float(u), 0);
                        auto& e = l.cell(grid(g.x), grid(g.z));
                        good = !e.blocked && e.rock < .1f && e.bank > 4 && e.brook > 3 && (std::abs(u) < 5 || !e.reserved) && std::abs(e.y - p.y) < 1.2f + .16f * std::abs(u);
                    }
                    if (!good) continue;
                    fit += .4f * c.forest;
                } else {
                    const float s = side(), off = room[kind] + roll(rng, 5, 26);
                    f.x = p.x - s * hz * off, f.z = p.z + s * hx * off;
                    if (!fits(f.x, f.z, room[kind], steep[kind], 60)) continue;
                    const float away = toPath(f.x, f.z);
                    if (away < room[kind] + 3.5f) continue;
                    const Point near_ = l.route.path[l.cell(grid(f.x), grid(f.z)).step];
                    f.yaw = steady::atan2(near_.x - f.x, near_.z - f.z);
                    auto& c = l.cell(grid(f.x), grid(f.z));
                    fit += (kind == Hall ? .5f : -.6f) * c.forest - .03f * away - 3 * c.slope - (kind == Hall ? 0 : .004f * max(0.f, c.bank - 30));
                }
                if (fit > score) score = fit, best = f;
            }
            if (score < -1e5f) continue;
            taken.push_back({best.x, best.z, room[kind]});
            if (kind == Gateway) {
                for (int u = -18; u <= 18; u += 3)
                    if (std::abs(u) > 4) {
                        const Point g = best.at(float(u), 0);
                        clear(g.x, g.z, 5);
                    }
                gateway(best);
            } else {
                clear(best.x, best.z, room[kind]);
                if (kind == Hall) hall(best);
                else if (kind == Farm) farm(best, rng.chance(55));
                else hamlet(best);
                trail(best.x, best.z, kind == Hall ? 6.5f : 8);
            }
            l.landmarks.push_back({names[kind], {best.x, l.height(best.x, best.z), best.z}});
            ++made;
        }
    }
};
}  // namespace

void places(Land& l) {
    Builder b(l);
    b.wonder();
    b.visit();
}
}  // namespace land
