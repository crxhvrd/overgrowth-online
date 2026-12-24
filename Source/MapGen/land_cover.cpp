#include "land.h"

namespace land {
enum Stock { Deciduous,
             Small,
             Young,
             Bush,
             Short,
             Sapling,
             Facade, MossFacade,
             Pillar, MossPillar,
             Block, MossBlock,
             Slope, MossSlope,
             Capital, MossCapital,
             Boulder, MossBoulder,
             Pale, PaleLichen,
             PaleTower, PaleTowerLichen,
             PaleShelf, PaleShelfLichen };
static Model bounds(const char* file, float x, float y, float z, int tris, float cx = 0, float cz = 0) {
    return {file, z, y, tris, 0, 0, x, cx, cz};
}
const Model models[] = {
    {"Plants/Trees/temperate/medium_deciduous_collide.xml", 2.85f, 3.456f, 3940, .193f, -.296f},
    {"Plants/Trees/temperate/small_deciduous.xml", 1.72f, 1.841f, 630, .034f, -.092f},
    {"Plants/Trees/temperate/young_evergreen.xml", 2.256f, 3.774f, 312, .011f, -.045f, 2.316f, -0.0023f, 0.0171f},
    {"Plants/Trees/temperate/thick_bush.xml", 4.05f, 4.591f, 329, -.037f, .136f},
    {"Plants/Trees/temperate/short_bush.xml", 5.06f, 3.778f, 201, .197f, .053f},
    {"Plants/Trees/temperate/deciduous_sapling.xml", .804f, 1.058f, 132, 0, 0, 1.09f, 0.0458f, -0.0956f},
    bounds("Environment/Rocks/strata_rocks/strata_rock_facade.xml", 4.24f, 11.19f, 11.52f, 328),
    bounds("Environment/Rocks/strata_rocks/strata_rock_facade_mossy.xml", 4.24f, 11.19f, 11.52f, 328),
    bounds("Environment/Rocks/strata_rocks/strata_rock_pillar.xml", 5.34f, 8.78f, 4.66f, 144),
    bounds("Environment/Rocks/strata_rocks/strata_rock_pillar_mossy.xml", 5.34f, 8.78f, 4.66f, 144),
    bounds("Environment/Rocks/strata_rocks/strata_rock_block.xml", 9.67f, 7.48f, 12.29f, 202),
    bounds("Environment/Rocks/strata_rocks/strata_rock_block_mossy.xml", 9.67f, 7.48f, 12.29f, 202),
    bounds("Environment/Rocks/strata_rocks/strata_rock_slope.xml", 5.54f, 7.88f, 11.72f, 224),
    bounds("Environment/Rocks/strata_rocks/strata_rock_slope_mossy.xml", 5.54f, 7.88f, 11.72f, 224),
    bounds("Environment/Rocks/strata_rocks/strata_rock_capital.xml", 13.79f, 4.35f, 15.65f, 232),
    bounds("Environment/Rocks/strata_rocks/strata_rock_capital_mossy.xml", 13.79f, 4.35f, 15.65f, 232),
    bounds("Environment/Rocks/strata_rocks/strata_rock_boulder.xml", 3.21f, 3.79f, 2.63f, 88),
    bounds("Environment/Rocks/strata_rocks/strata_rock_boulder_mossy.xml", 3.21f, 3.79f, 2.63f, 88),
    bounds("Environment/Cliffs/CliffRock_03_Detail.xml", 3.6f, 3.5f, 3.8f, 795),
    bounds("Environment/Cliffs/CliffRock_03_lichen.xml", 3.6f, 3.5f, 3.8f, 795),
    bounds("Environment/Cliffs/CliffRock_04_Detail.xml", 2.5f, 2.3f, 2.5f, 1482),
    bounds("Environment/Cliffs/CliffRock_04_lichen.xml", 2.5f, 2.3f, 2.5f, 1482),
    bounds("Environment/Cliffs/CliffRock_02_Detail.xml", 6.2f, 3.5f, 6.2f, 1500),
    bounds("Environment/Cliffs/CliffRock_02_lichen.xml", 6.2f, 3.5f, 6.2f, 1500)};

// Stock bounding boxes in local X,Y,Z, triangle count, X/Z of the lowest vertex.
static const Model gate = bounds("Buildings/Fence1.xml", 0.933f, 1.852f, 0.062f, 48, 0.2985f, 0.4072f);
static const Model basket = bounds("Environment/baskets/basket_bowl.xml", 0.533f, 0.352f, 0.497f, 326, -0.2500f, -0.0172f);
static const Model arm = bounds("Environment/Bones/DogArmBone_NoCollision.xml", 0.028f, 0.020f, 0.275f, 64, 0.4148f, -0.4650f);
static const Model spine = bounds("Environment/Bones/DogBackBone_NoCollision.xml", 0.092f, 0.073f, 0.080f, 250, -0.4589f, 0.2845f);
static const Model leg = bounds("Environment/Bones/DogLegBone_NoCollision.xml", 0.078f, 0.062f, 0.326f, 152, 0.1917f, -0.3915f);
static const Model skull = bounds("Environment/Bones/DogSkull_NoCollision.xml", 0.147f, 0.120f, 0.283f, 556, -0.1542f, -0.3916f);
static const Model tripod = bounds("Environment/camp/cook_tripod.xml", 0.639f, 1.078f, 0.686f, 228, 0.1744f, -0.4784f);
static const Model ash = bounds("Environment/camp/fire_ash.xml", 0.604f, 0.151f, 0.724f, 108, 0.4760f, -0.1284f);
static const Model pit = bounds("Environment/camp/fire_pit.xml", 1.016f, 0.203f, 1.054f, 631, -0.4121f, 0.2692f);
static const Model firewood = bounds("Environment/camp/fire_wood.xml", 0.587f, 0.261f, 0.493f, 456, -0.0493f, -0.4541f);
static const Model stake = bounds("Environment/camp/sharp_stick_long.xml", 0.209f, 2.370f, 0.140f, 86, 0.0418f, -0.1725f);
static const Model stick = bounds("Environment/camp/sharp_stick_short.xml", 0.138f, 2.189f, 0.128f, 70, -0.0328f, -0.3404f);
static const Model woodpile = bounds("Environment/camp/wood_pile.xml", 0.307f, 0.178f, 0.606f, 518, -0.0772f, -0.1857f);
static const Model graveBase = bounds("Environment/DogGrave/DogGraveBase.xml", 0.567f, 0.559f, 0.567f, 18, -0.5000f, -0.5000f);
static const Model plaque = bounds("Environment/DogGrave/DogGravePlank1.xml", 0.167f, 0.167f, 0.012f, 42, -0.0410f, 0.5000f);
static const Model gravePost = bounds("Environment/DogGrave/DogGravePost.xml", 0.200f, 2.336f, 0.196f, 28, -0.4499f, -0.4722f);
static const Model rail = bounds("Environment/Farm/FenceSystem_Corner_01.xml", 2.617f, 1.181f, 0.213f, 286, 0.4114f, -0.2013f);
static const Model halfRail = bounds("Environment/Farm/FenceSystem_Corner_02.xml", 2.576f, 1.181f, 0.212f, 150, 0.4289f, -0.2032f);
static const Model post = bounds("Environment/Farm/FenceSystem_Post_01.xml", 0.161f, 1.181f, 0.161f, 30, -0.5000f, -0.4300f);
static const Model darkRubble = bounds("Environment/Rocks/dark_rubble.xml", 3.430f, 0.854f, 3.578f, 828, 0.2608f, -0.3382f);
static const Model pebble = bounds("Environment/Rocks/lichen_rock_e.xml", 0.662f, 0.506f, 0.630f, 124, 0.1158f, 0.2243f);
static const Model rubble = bounds("Environment/Rocks/lichen_rubble.xml", 3.430f, 0.854f, 3.578f, 828, 0.2608f, -0.3382f);
static const Model flat = bounds("Environment/Rocks/medium_lichen_rock.xml", 2.121f, 0.996f, 1.386f, 146, 0.2761f, -0.1955f);
static const Model craglet = bounds("Environment/Rocks/rock1a_lichen.xml", 7.399f, 4.785f, 9.954f, 722, 0.0222f, 0.0834f);
static const Model statue = bounds("Environment/Statues/RobedStatue.xml", 3.788f, 11.663f, 5.093f, 753, 0.4521f, -0.1690f);
static const Model weed = bounds("Plants/Groundcover/ForkedWeed.xml", 0.626f, 0.669f, 0.532f, 122, -0.0190f, -0.0579f);
static const Model herbs = bounds("Plants/Groundcover/Groundcover1.xml", 0.733f, 0.145f, 0.963f, 17, -0.4468f, 0.1097f);
static const Model ground = bounds("Plants/Groundcover/Groundcover2.xml", 1.174f, 0.986f, 1.243f, 112, -0.2599f, 0.2222f);
static const Model honey = bounds("Plants/Groundcover/HoneySuckle.xml", 1.295f, 1.136f, 1.103f, 124, 0.2968f, 0.0267f);
static const Model rush = bounds("Plants/Groundcover/Grass/brushgrass_clump.xml", 0.587f, 1.190f, 0.612f, 16, 0.1039f, 0.1124f);
static const Model straw = bounds("Plants/Groundcover/Grass/fall_tall_grass.xml", 0.423f, 0.477f, 0.418f, 24, 0.1810f, 0.0996f);
static const Model redwood = bounds("Plants/Trees/Redwood/log1.xml", 3.735f, 1.496f, 6.721f, 578, 0.4437f, 0.0331f);
static const Model twig = bounds("Plants/Trees/temperate/broken_branch_bleached.xml", 3.383f, 1.398f, 0.624f, 96, -0.4723f, 0.2935f);
static const Model branch = bounds("Plants/Trees/temperate/broken_branch_mossy.xml", 3.383f, 1.398f, 0.624f, 96, -0.4723f, 0.2935f);
static const Model snapped = bounds("Plants/Trees/temperate/broken_branch_rotting.xml", 3.383f, 1.398f, 0.624f, 96, -0.4723f, 0.2935f);
static const Model bough = bounds("Plants/Trees/temperate/dead_bough.xml", 4.033f, 2.110f, 2.330f, 148, 0.4327f, -0.2950f);
static const Model drift = bounds("Plants/Trees/temperate/evergreen_log_bleached.xml", 28.653f, 4.081f, 6.005f, 568, 0.4553f, 0.0904f);
static const Model logMoss = bounds("Plants/Trees/temperate/evergreen_log_mossy.xml", 28.653f, 4.081f, 6.005f, 568, 0.4553f, 0.0904f);
static const Model logRot = bounds("Plants/Trees/temperate/evergreen_log_rotting.xml", 28.653f, 4.081f, 6.005f, 568, 0.4553f, 0.0904f);
static const Model root = bounds("Plants/Trees/temperate/evergreen_roots_mossy.xml", 3.106f, 1.516f, 5.182f, 306, 0.3818f, 0.4281f);
static const Model rootRot = bounds("Plants/Trees/temperate/evergreen_roots_rotting.xml", 3.106f, 1.516f, 5.182f, 306, 0.3818f, 0.4281f);
static const Model stump = bounds("Plants/Trees/temperate/evergreen_stump_mossy.xml", 4.404f, 8.597f, 4.092f, 318, -0.0858f, -0.1100f);
static const Model stumpRot = bounds("Plants/Trees/temperate/evergreen_stump_rotting.xml", 4.404f, 8.597f, 4.092f, 318, -0.0858f, -0.1100f);
static const Model fern = bounds("Plants/Trees/temperate/low_fern_.xml", 2.053f, 0.850f, 1.980f, 115, 0.2811f, 0.4156f);
static const Model snag = bounds("Plants/Trees/temperate/mossy_trunk_rotting.xml", 6.683f, 20.417f, 6.331f, 2449, -0.4812f, 0.1773f);
static const Model driftSmall = bounds("Plants/Trees/temperate/small_evergreen_log_bleached.xml", 10.565f, 2.427f, 1.219f, 147, 0.3302f, 0.0857f);
static const Model logSmall = bounds("Plants/Trees/temperate/small_evergreen_log_mossy.xml", 10.565f, 2.427f, 1.219f, 147, 0.3302f, 0.0857f);
static const Model logBroken = bounds("Plants/Trees/temperate/small_evergreen_log_rotting.xml", 10.565f, 2.427f, 1.219f, 147, 0.3302f, 0.0857f);
static const Model fernTall = bounds("Plants/Trees/temperate/tall_fern_green.xml", 1.681f, 1.545f, 1.659f, 360, -0.0501f, -0.1031f);

// Along the path and across it (to its left), at any sample
static Point heading(const Land& l, int i) {
    auto& p = l.route.path;
    const int n = int(p.size());
    auto &a = p[max(0, i - 2)], &b = p[min(n - 1, i + 2)];
    const float d = max(.01f, len(b.x - a.x, b.z - a.z));
    return {(b.x - a.x) / d, 0, (b.z - a.z) / d};
}
// So many metres to the side of a sample
static Point beside(const Land& l, int i, float off) {
    Point p = l.route.path[i], d = heading(l, i);
    return {p.x - d.z * off, p.y, p.z + d.x * off};
}

static float distanceToPath(const Land& l, float x, float z) {
    // (the cells round here know their nearest samples: only those and their neighbours)
    float d = 1e9f;
    int last = -100;
    for (int v = -1; v <= 1; ++v)
        for (int u = -1; u <= 1; ++u) {
            const int step = l.cell(std::clamp(grid(x) + u, -H, H - 1), std::clamp(grid(z) + v, -H, H - 1)).step;
            if (std::abs(step - last) < 3) continue;
            last = step;
            for (int i = max(0, step - 6); i <= min(int(l.route.path.size()) - 1, step + 6); ++i) {
                auto& p = l.route.path[i];
                d = min(d, sq(p.x - x) + sq(p.z - z));
            }
        }
    return std::sqrt(d);
}

static bool drowned(const Land& l, float x, float z) {
    auto& c = l.cell(grid(x), grid(z));
    return c.bank <= 0 || (c.bank < 30 && l.height(x, z) <= c.water);
}

// The waters' edges, a point about every metre, `nx nz` pointing to the land
struct Edge {
    float x, z, nx, nz;
};
static vector<Edge> shoreline(const Land& l, int reach) {
    vector<Edge> edges;
    for (int z = -reach; z <= reach; ++z)
        for (int x = -reach; x <= reach; ++x) {
            auto& c = l.cell(x, z);
            if (c.bank <= 0 || c.bank > 1) continue;
            float nx = l.cell(x + 3, z).bank - l.cell(x - 3, z).bank, nz = l.cell(x, z + 3).bank - l.cell(x, z - 3).bank;
            const float d = len(nx, nz);
            if (d < 1) continue;  // (a spit or a neck: no side to speak of)
            edges.push_back({x - nx / d * c.bank, z - nz / d * c.bank, nx / d, nz / d});
        }
    return edges;
}

static void ecology(Land& l) {
    unsigned k = l.key;
    // How open the country beside the path is, sample by sample: at the start, the widest view and the fords always, elsewhere in stretches
    const int steps = int(l.route.path.size());
    vector<float> view(steps);
    for (int i = 0; i < steps; ++i) {
        float v = smooth(-.12f, .3f, noise(float(i), 17, 160, k + 36) + .5f * l.open - .22f);
        v = max(v, 1 - smooth(25, 70, float(i)));
        v = max(v, 1 - smooth(30, 85, std::abs(float(i - l.route.high))));
        for (auto& f : l.route.fords) v = max(v, 1 - smooth(25, 75, std::abs(float(i - f.at))));
        view[i] = v;
    }
    // One wooded tongue that reaches the path, where it is least open
    int tongue = steps / 2;
    for (int i = steps / 4; i < steps * 3 / 4; ++i)
        if (view[i] < view[tongue] - .02f) tongue = i;
    const Point wood = beside(l, tongue, l.key % 2 ? 36.f : -36.f), along = heading(l, tongue);
    for (int z = -H; z < H; ++z)
        for (int x = -H; x < H; ++x) {
            Cell& c = l.cells[at(x, z)];
            float dx = (l.cell(min(511, x + 3), z).y - l.cell(max(-512, x - 3), z).y) / 6;
            float dz = (l.cell(x, min(511, z + 3)).y - l.cell(x, max(-512, z - 3)).y) / 6;
            c.slope = len(dx, dz);
            float north = (.5f * dx + .8f * dz) / (.24f + c.slope);
            float h = c.y - c.low;
            float g = noise(float(x), float(z), 39, k + 34), small = noise(float(x), float(z), 13, k + 35);
            c.wet = sat(.46f + .2f * north + .23f * g + .34f * c.runoff + .54f * (1 - smooth(0, 18, min(c.bank, c.brook))) - h * .003f);
            c.stone = smooth(1.03f, 1.65f, c.slope + .34f * g + .19f * small);
            float warp = noise(float(x), float(z), 85, k + 31);
            float grove = noise(x + 32 * warp, z + 26 * g, 117, k + 32) + .36f * g + .14f * small;
            float score = grove + .35f * c.wet + .19f * north + .28f * smooth(.12f, .54f, c.slope);
            score += .22f * smooth(15, 68, h) - .18f - .42f * l.open + l.look.thick;
            // (whole woods and whole clearings, not one even mottle; the map's end always wooded, its inner edge anywhere but straight)
            score += .42f * noise(float(x), float(z), 290, k + 37);
            const float broad = noise(float(x), float(z), 210, k + 38);
            score += 1.25f * smooth(352, 452, mix(len(float(x), float(z)) * .84f, float(max(std::abs(x), std::abs(z))), smooth(400, 470, float(max(std::abs(x), std::abs(z))))) + 48 * warp + 62 * broad);
            score -= 1.65f * (1 - smooth(14, 77, c.trail)) * view[c.step];
            const float u = (x - wood.x) * along.x + (z - wood.z) * along.z, v = (z - wood.z) * along.x - (x - wood.x) * along.z;
            score = max(score, 1.2f - len(u / 68, v / 54) + .12f * small);
            c.forest = smooth(-.12f, .10f, score) * (1 - c.stone) * smooth(1, 6, c.bank) * smooth(-2, 6, c.opening) * smooth(2, 7, c.trail);
            c.forest *= (1 - smooth(.15f, .7f, l.shoreSand(x, z))) * (1 - .97f * smooth(.25f, .75f, c.drift));  // (no wood stands on a beach, nor on open dunes)
        }
}

// Paint an inset, oriented footprint with a bevel at the rim. The coverage
// estimate only counts rock above the ground. Root clearance uses the larger
// box, including the overhang of the tilted brow and one sample of padding.
static void footprint(Land& l, const Object& o) {
    const auto& m = models[o.model];
    float a = 1 - 2 * o.qy * o.qy, b = 2 * o.qy * o.qw;
    float rx = m.depth * o.sx * .5f, rz = m.width * o.sz * .5f;
    float pad = .9f + .5f * o.height * std::abs(l.dip);
    float top = o.foot.y + o.height;
    int r = int(o.radius + 10);
    for (int z = max(-H, grid(o.foot.z) - r); z <= min(H - 1, grid(o.foot.z) + r); ++z)
        for (int x = max(-H, grid(o.foot.x) - r); x <= min(H - 1, grid(o.foot.x) + r); ++x) {
            auto& c = l.cells[at(x, z)];
            float dx = x - o.foot.x, dz = z - o.foot.z;
            float u = std::abs(a * dx - b * dz), v = std::abs(b * dx + a * dz);
            float above = top + dx * l.dip - c.y;
            if (above > -.8f && u < rx + pad && v < rz + pad) c.blocked = true;
            if (o.kind == Crag && u < rx + 8 && v < rz + 6 && above < 9 && above > -9) c.ledge = true;
            float q = sq(u / rx) + sq(v / rz);
            if (q < .81f)
                c.rock = max(c.rock, above - o.height * (.06f + .44f * q * q));
        }
}

struct Face {
    float x, z, nx, nz, width, depth, height;
};

struct Cliffs {
    Land& l;
    Random rng;
    int tris = 0;
    bool wading = false;  // (a sea cliff's blocks stand in the surf)
    vector<Face> faces;
    const Look look;
    explicit Cliffs(Land& land) : l(land), rng({land.seed}, mapgen::kStreamCover), look(land.look) {}

    // Four rock provinces, meeting off the middle.
    // Occasionally one of them is pale limestone, including its scree.
    int material(int model, int x, int z) const {
        auto& c = l.cell(x, z);
        int side = (x + .3f * z > 60 * noise(float(z), 7, 200, l.key + 90) ? 1 : 0) + (z - .3f * x > 60 * noise(float(x), 9, 200, l.key + 91) ? 2 : 0);
        bool fault = x + .53f * z > 278 + 63 * noise(float(x), float(z), 153, l.key + 92);
        if ((int(l.key % 10) == side) != fault) {
            if (model == Capital || model == Slope) model = PaleShelf;
            else if (model == Boulder) model = (x * 7 + z * 13) % 4 ? Pale : PaleTower;  // (the flat one alone, in a row, was a stack of pancakes)
            else if (model == Pillar) model = PaleTower;
            else model = Pale;
        }
        bool shade = l.height(x + 9.f, z + 9.f) > c.y + 7;
        return model + (c.bank < 34 || shade || c.wet > .67f);
    }

    // Local X is across the cliff, Z along it. For slopes the low end is -X.
    bool put(int type, float x, float z, float yaw, float height, float bury, Kind kind = Crag) {
        if (std::abs(x) > 510 || std::abs(z) > 510 || l.objects.size() >= 4000) return false;
        int id = material(type, grid(x), grid(z));
        auto& m = models[id];
        if (tris + m.tris > 1500000) return false;
        float sy = height / m.height;
        float sx = sy * roll(rng, .81f, 1.13f), sz = sy * roll(rng, .9f, 1.23f);
        if (type == Facade && id < Pale) sx = sy * roll(rng, 1.09f, 1.37f);
        if (id == Pale || id == PaleLichen) sx = sy * roll(rng, .78f, .93f);
        if (type == Block || type == Capital) {
            sx = sy * roll(rng, .66f, .86f);
            sz = sy * roll(rng, .81f, 1.05f);
        }
        float radius = .5f * (len(m.depth * sx, m.width * sz) + height * std::abs(l.dip));
        const auto& c = l.cell(grid(x), grid(z));
        if (c.opening <= radius + 1 || (c.bank < radius + .5f && !wading) || c.brook < radius + 1 || distanceToPath(l, x, z) < radius + 3.5f) return false;
        if (type == Slope) yaw += 3.14159265f;
        else if (kind == Crag && rng.chance(42))
            yaw += 3.14159265f;
        Point foot = {x, l.height(x, z) - height * bury, z};
        l.objects.push_back({kind, id, foot, sy, radius, height, steady::sin(.5f * yaw), steady::cos(.5f * yaw),
                             roll(rng, .83f, 1.04f), false, sx, sz, kind == Crag && rng.chance(46)});
        tris += m.tris;
        if (kind == Crag) footprint(l, l.objects.back());
        return true;
    }

    // Stone groups are provisional until at least three fit. Only then
    // reserve their ground, so a rejected group leaves no bare patch.
    bool finishGroup(size_t first) {
        if (l.objects.size() - first < 3) {
            while (l.objects.size() > first) {
                tris -= models[l.objects.back().model].tris;
                l.objects.pop_back();
            }
            return false;
        }
        for (size_t i = first; i < l.objects.size(); ++i) footprint(l, l.objects[i]);
        return true;
    }

    // Start on the steepest unfilled riser. Walk both ways along its strike,
    // correcting the tangent prediction back onto the same dipping bed.
    void wallAt(int x, int z, int direction, bool gap, float width = 0) {
        for (int step = 0; step < 24 && l.objects.size() < 2300 && tris < 1080000; ++step) {
            auto& c = l.cell(x, z);
            float nx = l.height(x - 7.f, float(z)) - l.height(x + 7.f, float(z));
            float nz = l.height(float(x), z - 7.f) - l.height(float(x), z + 7.f);
            float rise = len(nx, nz);
            if (rise < 8) return;
            nx /= rise;
            nz /= rise;
            float yaw = steady::atan2(-nz, nx);
            if (direction > 0 || step) {
                int pick = rng.range(0, 99);
                int type = pick < 47 ? Facade : pick < 66 ? Block
                                            : pick < 81   ? Pillar
                                                          : Slope;
                float h = std::clamp(10 + rise * .88f, 23.f, 43.f) * roll(rng, .75f, 1.21f);
                if (gap) h *= .78f;
                if (type == Block) h *= .72f;
                if (type == Slope) h *= .84f;
                float offset = roll(rng, -.65f, 1.5f);
                float angle = yaw + roll(rng, -.27f, .27f);
                float sink = roll(rng, .33f, .49f);
                if (look.rims) {
                    // Nothing stands above the edge one looks over from: the sea's cliffs, the canyons' rims
                    float top = c.y;
                    for (int j = 4; j <= 20; j += 4) top = max(top, l.height(x - j * nx, z - j * nz));
                    h = std::clamp((top + roll(rng, -1.5f, 1) - c.y) / (1 - sink), 8.f, h);
                }
                if (!put(type, x + offset * nx, z + offset * nz, angle, h, sink) &&
                    !put(Pillar, float(x), float(z), yaw, .73f * h, sink)) return;
                auto& o = l.objects.back();
                auto& m = models[o.model];
                faces.push_back({o.foot.x, o.foot.z, nx, nz, m.width * o.sz, m.depth * o.sx, o.height});
                width = faces.back().width;
            }
            if (gap) return;
            float stride = direction * std::clamp(.52f * width, 9.f, 23.f);
            float best = .76f;
            int bx = x, bz = z;
            for (int j = -12; j <= 12; j += 2) {
                int u = grid(x - stride * nz + j * nx), v = grid(z + stride * nx + j * nz);
                if (std::abs(u) > 509 || std::abs(v) > 509) continue;
                auto& next = l.cell(u, v);
                float error = std::abs(next.y - c.y - (u - x) * l.dip);
                float score = min(next.slope, 3.f) - .084f * error - .026f * std::abs(j);
                if (next.rock == 0 && error < 12 && score > best) {
                    best = score;
                    bx = u;
                    bz = v;
                }
            }
            if (bx == x && bz == z) return;
            x = bx;
            z = bz;
        }
    }

    void walls() {
        vector<int> band;
        for (int z = -509; z <= 509; z += 3)
            for (int x = -509; x <= 509; x += 3)
                if (l.cell(x, z).slope > 1) band.push_back(at(x, z));
        std::stable_sort(band.begin(), band.end(), [&](int a, int b) { return l.cells[a].slope > l.cells[b].slope; });
        for (bool gap : {false, true}) {
            if (gap) std::stable_sort(band.begin(), band.end(), [&](int a, int b) { return l.cells[a].trail < l.cells[b].trail; });
            for (int i : band) {
                if (l.cells[i].rock > 0) continue;
                int x = i % N - H, z = 511 - i / N;
                int open = 0;
                for (int v = -9; v <= 9; v += 3)
                    for (int u = -9; u <= 9; u += 3) {
                        auto& c = l.cell(std::clamp(x + u, -H, H - 1), std::clamp(z + v, -H, H - 1));
                        if (c.slope > .95f && c.rock == 0) ++open;
                    }
                // Close smaller seams on walls seen from the pass.
                if (open < (gap ? (l.cells[i].trail < 200 ? 2 : 6) : 18)) continue;
                size_t start = faces.size();
                wallAt(x, z, 1, gap);
                if (!gap && faces.size() > start) wallAt(x, z, -1, false, faces[start].width);
            }
        }
    }

    void dress() {
        // Shuffle before spending the remaining budget, so neither end of a
        // wall gets all the buttresses. Lobes stand proud of the joints.
        for (int i = int(faces.size()) - 1; i > 0; --i)
            std::swap(faces[i], faces[rng.range(0, i)]);
        for (auto& f : faces) {
            if (l.objects.size() >= 2770 || tris >= 1190000) break;
            float yaw = steady::atan2(-f.nz, f.nx);
            // Prefer the exposed end of the face at bends and steps.
            float front = f.depth * .48f;
            float side = .36f * f.width;
            float x = f.x + front * f.nx, z = f.z + front * f.nz;
            float left = l.height(x + side * f.nz, z - side * f.nx);
            float right = l.height(x - side * f.nz, z + side * f.nx);
            if (left < right + roll(rng, -4, 4)) side = -side;
            x -= side * f.nz;
            z += side * f.nx;
            if (rng.chance(76)) {
                int id = rng.chance(79) ? Pillar : Slope;
                float h = f.height * roll(rng, .57f, .99f);
                put(id, x, z, yaw + roll(rng, -.36f, .36f), h, .35f);
            }
            if (rng.chance(26)) {
                // Find the first soil shelf behind the lip. Sink a broad cap
                // flush with its turf so the outer edge projects over the wall.
                for (int j = 3; j <= 14; ++j) {
                    x = f.x - f.nx * j;
                    z = f.z - f.nz * j;
                    if (std::abs(x) > 510 || std::abs(z) > 510) break;
                    if (l.cell(grid(x), grid(z)).slope > .68f) continue;
                    put(Capital, x, z, yaw, roll(rng, 5, 8), .5f);
                    break;
                }
            }
        }
        for (auto& f : faces) {
            if (l.objects.size() >= 3430 || tris > 1300000) break;
            size_t first = l.objects.size();
            float run = .5f * f.depth;
            float yaw = steady::atan2(-f.nz, f.nx);
            float size = roll(rng, 5, 12);
            float spread = roll(rng, -.3f, .3f) * f.width;
            int n = rng.range(3, 7);
            for (int j = 0; j < n; ++j) {
                float offset = spread + roll(rng, -.27f, .27f) * (run + 2);
                float x = f.x + run * f.nx - offset * f.nz, z = f.z + run * f.nz + offset * f.nx;
                if (std::abs(x) > 510 || std::abs(z) > 510 || l.cell(grid(x), grid(z)).slope > 1.1f) break;
                if (!put(j == 0 ? Block : Boulder, x, z, j ? roll(rng, -3.14f, 3.14f) : yaw + roll(rng, -1, 1), size, roll(rng, .36f, .58f), Stone)) break;
                run += .63f * size;
                size *= roll(rng, .54f, .84f);
            }
            finishGroup(first);
        }
    }

    void groups() {
        // Loose trains on convex shoulders and occasional low meadow shelves.
        // The largest piece anchors the smaller ones along the same strike.
        int px = 0, pz = 0;
        for (int z = -340; z <= 340; ++z)
            for (int x = -340; x <= 340; ++x)
                if (l.cell(x, z).y > l.cell(px, pz).y) {
                    px = x;
                    pz = z;
                }
        for (int i = 0, count = 0; i < 1200 && count < 40; ++i) {
            int x = rng.range(-401, 401), z = rng.range(-401, 401);
            if (i == 0) {
                x = px;
                z = pz;
            }
            auto& c = l.cell(x, z);
            if (i && (c.blocked || c.slope > .51f || c.bank < 35 || c.trail < 21 || c.opening < 23)) continue;
            float crest = 4 * c.y - l.cell(x - 18, z).y - l.cell(x + 18, z).y - l.cell(x, z - 18).y - l.cell(x, z + 18).y;
            if (i && crest < 6 && (c.forest > .3f || !rng.chance(12))) continue;
            float angle = roll(rng, -3.14f, 3.14f), size = crest > 6 ? roll(rng, 9, 21) : roll(rng, 4, 9);
            if (!i) size = 24;
            int n = i ? rng.range(3, 8) : 7;
            size_t first = l.objects.size();
            for (int j = 0; j < n; ++j) {
                float along = .22f * size * (j % 2 ? j + 1 : -j);
                float across = roll(rng, -.28f, .28f) * size;
                float u = x + along * steady::sin(angle) + across * steady::cos(angle);
                float v = z + along * steady::cos(angle) - across * steady::sin(angle);
                float h = size * (1 - .68f * j / n);
                int type = j == 0 ? (i ? Block : Facade) : rng.chance(50) ? Pillar : Boulder;
                // (each lies its own way: the same boulder in a row at one angle read as a stack of pancakes)
                if (!put(type, u, v, j ? roll(rng, -3.14f, 3.14f) : angle, h * (j ? roll(rng, .6f, 1.15f) : 1), roll(rng, .4f, .58f), Stone)) break;
            }
            if (finishGroup(first)) ++count;
        }
        const auto edges = shoreline(l, 438);
        for (int i = 0; i < min(150, int(edges.size() * look.shoreRocks / 25)); ++i) {
            const auto e = edges[rng.range(0, int(edges.size()) - 1)];
            size_t first = l.objects.size();
            float size = roll(rng, 1.6f, 5.3f);
            for (int j = 0; j < 5; ++j) {
                float off = size * 1.2f + roll(rng, 1, 3), side = roll(rng, -4, 4);
                if (!put(Boulder, e.x + off * e.nx - side * e.nz, e.z + off * e.nz + side * e.nx, roll(rng, -3, 3), size, .41f, Stone)) break;
                size *= .73f;
            }
            finishGroup(first);
        }
    }
};

// Paint overlapping discs at sub-metre intervals. Distance to the sampled
// x-column alone would pinch the track to a thread on its diagonal stretches.
static void track(Land& l, float x, float z, float radius, float strength) {
    for (int v = grid(z) - 3; v <= grid(z) + 3; ++v)
        for (int u = grid(x) - 3; u <= grid(x) + 3; ++u) {
            auto& c = l.cells[at(u, v)];
            float t = 1 - smooth(radius - .54f, radius + .54f, len(u - x, v - z));
            c.wear = max(c.wear, t * strength);
        }
}

struct Details {
    Land& l;
    Random rng;
    size_t limit = 25000;
    explicit Details(Land& land) : l(land), rng({land.seed}, mapgen::kStreamPaths) {}

    float angle() { return roll(rng, -3.14159f, 3.14159f); }

    // Fit both axes of a support plane over the footprint. Rotate local up
    // onto its normal after yaw, keeping the bottom pivot fixed in world space.
    bool put(const Model& m, float x, float z, float yaw, float scale, float bury = .19f,
             float vertical = 1, float conform = 1, Support support = Soil) {
        if (l.props.size() >= limit || std::abs(x) > 500 || std::abs(z) > 500) return false;
        float a = m.depth * scale * .5f, b = m.width * scale * .5f, h = m.height * scale * vertical;
        float radius = len(a, b);
        auto& c = l.cell(grid(x), grid(z));
        if (c.opening < radius + .8f || c.rock > .12f || c.trunk) return false;
        if (support != Tread && distanceToPath(l, x, z) <= 2.6f + radius) return false;
        float cs = steady::cos(yaw), sn = steady::sin(yaw);
        auto sample = [&](float u, float v) { return l.height(x + u * cs + v * sn, z - u * sn + v * cs); };
        float u = (sample(a, 0) - sample(-a, 0)) * conform / (2 * a);
        float v = (sample(0, b) - sample(0, -b)) * conform / (2 * b);
        float gx = cs * u + sn * v, gz = cs * v - sn * u;
        float up = 1 / std::sqrt(1 + gx * gx + gz * gz);
        float w = std::sqrt(.5f + .5f * up), k = up / (2 * w);
        float s = steady::sin(.5f * yaw), t = steady::cos(.5f * yaw);
        float rise = (.5f - bury) * h * up;
        Point centre{x - rise * gx, l.height(x, z) + rise, z - rise * gz};
        Prop prop{&m, centre, {scale, vertical * scale, scale}, -k * (gz * t + gx * s), w * s, k * (gx * t - gz * s), w * t, roll(rng, .76f, 1.02f), radius, support};
        auto depth = [&](Point p) { return l.height(p.x, p.z) - p.y; };
        if (support == Span || &m == &logMoss || &m == &logRot || &m == &logSmall ||
            &m == &logBroken || &m == &drift || &m == &driftSmall || &m == &redwood) {
            float dx = a > b ? .41f : 0, dz = a > b ? 0 : .41f;
            auto left = prop.local(-dx, -.5f, -dz), right = prop.local(dx, -.5f, dz);
            if (l.cell(grid(left.x), grid(left.z)).trunk || l.cell(grid(right.x), grid(right.z)).trunk) return false;
            float lo = depth(left), hi = depth(right);
            float adjust = min(lo, hi) - (&m == &logRot || &m == &logMoss || &m == &drift ? .275f : .14f) * h;
            if (support != Span) adjust = min(adjust, depth(prop.local(0, -.5f, 0)) - .11f * h);
            if (max(lo, hi) - adjust > .30f * h || depth(prop.local(0, -.5f, 0)) - adjust > .30f * h) return false;
            prop.centre.y += adjust;
        }
        if (support != Span) {
            // On convex terrain the box can touch while a branch's actual
            // contact point is still clear of the soil. Test the vertex too.
            float sink = depth(prop.local(m.contactX, -.5f, m.contactZ));
            prop.centre.y -= max(0.f, min(.012f, .085f * h) - sink);
            float embed = depth(prop.local(0, -.5f, 0)) / h;
            if (embed < .099f || embed > .301f) return false;
        }
        l.props.push_back(prop);
        return true;
    }

    // Reserve the crown before planting live trees. Light reaches the fallen
    // trunk and its broken tip, where the next generation comes up in clumps.
    void reserve(float x, float z, float radius) {
        int r = int(radius + 2);
        for (int v = grid(z) - r; v <= grid(z) + r; ++v)
            for (int u = grid(x) - r; u <= grid(x) + r; ++u) {
                float d = len(u - x, v - z);
                if (d > radius) continue;
                auto& c = l.cells[at(u, v)];
                c.reserved = true;
                c.forest *= smooth(.3f * radius, radius, d);
            }
    }

    void clump(const Model& m, float x, float z, int n, float spread, float size) {
        for (int j = 0; j < n; ++j) {
            float a = angle(), d = roll(rng, 0, spread);
            float u = x + d * steady::cos(a), v = z - d * steady::sin(a);
            auto& c = l.cell(grid(u), grid(v));
            if (c.slope > .91f || c.bank < .85f || c.brook < .35f || c.wear > .24f) continue;
            if (l.sandy(grid(u), grid(v)) > .35f && &m != &straw) continue;  // (nothing green on bare sand but dry grass)
            float s = size * roll(rng, .59f, 1.24f);
            put(m, u, v, angle(), s, .13f, 1, .43f);
        }
    }

    void windfalls() {
        for (int i = 0, n = 0; i < 3200 && n < 95; ++i) {
            float x = roll(rng, -340, 340), z = roll(rng, -341, 341);
            if (i < 620) {
                const Point p = beside(l, rng.range(0, int(l.route.path.size()) - 1), roll(rng, -36, 36));
                x = p.x;
                z = p.z;
            }
            auto& c = l.cell(grid(x), grid(z));
            if (c.reserved || c.blocked || c.forest < .81f || c.opening < 12 ||
                c.bank < 15 || c.brook < 10 || c.trail < 12 || c.slope > .45f) continue;
            float a = angle(), dx = steady::cos(a), dz = -steady::sin(a);
            float s = roll(rng, .29f, .48f), r = .46f * logMoss.depth * s;
            float u = x + dx * r, v = z + dz * r;
            if (l.cell(grid(u), grid(v)).blocked || l.cell(grid(u), grid(v)).reserved ||
                std::abs(l.height(u, v) + l.height(x - dx * r, z - dz * r) - 2 * c.y) > .36f) continue;
            bool moss = c.wet > .47f;
            if (!put(moss ? logMoss : logRot, x, z, a, s, .29f)) continue;
            put(moss ? root : rootRot, u, v, a + 1.57f, .63f, .24f, 1.65f);
            if (rng.chance(53)) put(moss ? stump : stumpRot, u + dx, v + dz, a, .29f, .16f, .68f);
            reserve(x, z, r + 5);
            for (int j = 0; j < 4; ++j) {
                float along = roll(rng, -r, .7f * r), side = (j % 2 ? -1 : 1) * roll(rng, 1, 3);
                float fx = x + dx * along - dz * side, fz = z + dz * along + dx * side;
                clump(j ? fernTall : fern, fx, fz, 4, 1.9f, .87f);
                if (j < 2) clump(c.y > 65 ? models[Young] : models[Sapling], fx, fz, 3, 2.5f, c.y > 65 ? .85f : 2.1f);
                put(j % 2 ? branch : bough, fx, fz, angle(), .56f, .17f);
            }
            ++n;
        }
    }

    void forestFloor() {
        for (auto& o : l.objects) {
            if (o.kind != Tree || max(std::abs(o.foot.x), std::abs(o.foot.z)) > wall) continue;
            float x = o.foot.x, z = o.foot.z;
            auto& c = l.cell(grid(x), grid(z));
            bool near = c.trail < 62;
            float a = angle(), d = roll(rng, 2.3f, 5.4f);
            float u = x + d * steady::cos(a), v = z - d * steady::sin(a);
            auto& soil = l.cell(grid(u), grid(v));
            if (soil.bank < 3 || soil.blocked || soil.reserved || soil.slope > .77f) continue;
            if (rng.chance(near ? 68 : 29)) {
                put(c.wet > .5f ? branch : snapped, u, v, a, roll(rng, .28f, .72f), .13f);
                put(bough, u + roll(rng, -1, 1), v + roll(rng, -1, 1), angle(), roll(rng, .22f, .52f));
            }
            if (rng.chance(near ? 30 : 11)) {
                bool evergreen = l.baked && o.model >= 3;
                clump(evergreen ? models[Young] : models[Sapling], u, v, rng.range(2, 5), 2, evergreen ? .67f : 1.85f);
            }
            if (rng.chance(near ? 23 : 9)) {
                if (rng.chance(45)) {
                    put(c.ledge ? snag : stumpRot, u, v, angle(), roll(rng, .17f, .34f), .15f, .83f, .1f);
                    clump(fern, u, v, 3, 1.4f, .71f);
                } else if (soil.slope < .4f && soil.bank > 6) {
                    const auto& m = rng.chance(18) ? redwood : c.wet > .53f ? logSmall
                                                                            : logBroken;
                    put(m, u, v, a + 1.57f, roll(rng, .4f, .72f), .21f);
                }
            }
            if (rng.chance(near ? 74 : 34)) {
                bool damp = soil.wet > .62f || l.height(u, v + 3) < soil.y - .6f;
                const auto& m = damp ? fernTall : soil.forest < .58f ? honey
                                              : rng.chance(55)       ? ground
                                                                     : fern;
                clump(m, u, v, rng.range(3, 6), 2.3f, .93f);
                clump(rng.chance(50) ? weed : herbs, u + 1, v, 2, 1.5f, 1);
            }
        }
    }

    void scree(const vector<Face>& faces) {
        // Walk downhill out of each buttress until the soil emerges, then
        // splay the fan and reduce the size of the fragments along its run.
        size_t stop = l.props.size() + 2550;
        for (auto& f : faces) {
            if (l.props.size() >= stop) break;
            if (max(std::abs(f.x), std::abs(f.z)) > wall || !rng.chance(66)) continue;
            float run = .39f * f.depth, along = roll(rng, -.32f, .32f) * f.width;
            float x = f.x - along * f.nz, z = f.z + along * f.nx;
            for (; run < .67f * f.depth + 16; run += 1.5f) {
                auto& c = l.cell(grid(x + run * f.nx), grid(z + run * f.nz));
                if (c.rock < .1f && c.slope < .84f) break;
            }
            float size = roll(rng, 1.2f, 2.7f);
            for (int j = 0; j < 9; ++j) {
                float side = roll(rng, -1, 1) * (.83f + .41f * j);
                float u = x + run * f.nx - side * f.nz, v = z + run * f.nz + side * f.nx;
                auto& c = l.cell(grid(u), grid(v));
                if (c.bank < 2 || c.brook < 2 || c.reserved || c.slope > 1.1f) break;
                const auto& m = j == 0  ? (rng.chance(65) ? models[MossBoulder] : craglet)
                                : j < 3 ? flat
                                : j < 6 ? (c.wet > .58f ? darkRubble : rubble)
                                        : pebble;
                put(m, u, v, angle(), size / max(m.depth, m.width), .29f, 1, .74f);
                if (j == 1) clump(c.wet > .57f ? fern : honey, u, v, 3, 1.3f, .73f);
                run += size * .84f;
                size *= roll(rng, .67f, .87f);
            }
        }
        for (int i = 0, n = 0; i < 6000 && n < 115 && l.props.size() < stop + 1050; ++i) {
            int x = rng.range(-366, 366), z = rng.range(-366, 366);
            auto& c = l.cell(x, z);
            if (c.reserved || c.bank < 18 || c.brook < 5 || c.slope > .72f || c.trail < 11 || c.rock > 0) continue;
            if (c.ledge) {
                clump(c.wet > .49f ? fernTall : ground, float(x), float(z), 5, 2.3f, .75f);
                continue;
            }
            float ridge = 4 * c.y - l.cell(x + 13, z).y - l.cell(x - 13, z).y - l.cell(x, z + 13).y - l.cell(x, z - 13).y;
            if (ridge < 5 || c.forest > .6f) continue;
            float a = angle();
            if (!put(craglet, float(x), float(z), a, .42f, .3f, .69f)) continue;
            ++n;
            for (int j = 1; j <= 4; ++j)
                put(flat, x + j * steady::cos(a), z - j * steady::sin(a), a, 1.25f - j * .22f, .3f);
            clump(weed, x - 1.f, z + 1.f, 4, 1.5f, .88f);
        }
    }

    void landmarks() {
        enum Site { Camp,
                    Field,
                    Grave,
                    Bones,
                    Statue,
                    Ring,
                    Elder };
        const char* names[] = {"Camp", "Field", "Grave", "Bones", "Statue", "Stone circle", "Old elm"};
        Site order[] = {Camp, Field, Grave, Bones, Statue, Ring, Elder};
        int count = rng.range(3, 6) + int(l.landmarks.size());  // (besides the wonder and the places)
        for (int k = 6; k > 0; --k) std::swap(order[k], order[rng.range(0, k)]);
        for (auto site : order) {
            if (int(l.landmarks.size()) == count) break;
            if (site == Elder && !l.baked) continue;
            float room = site == Field ? 10.f : site == Elder ? 13.f
                                            : site == Ring    ? 8.f
                                            : site == Bones   ? 3.f
                                                              : 5.f;
            Point best{};
            float score = -1e6f;
            for (int j = 0; j < 1800; ++j) {
                const int from = rng.range(17, int(l.route.path.size()) - 18);
                auto p = beside(l, from, roll(rng, room + 5, site == Bones ? 112.f : 43.f) * (rng.chance(50) ? 1 : -1));
                if (max(std::abs(p.x), std::abs(p.z)) > wall - 10) continue;
                auto& c = l.cell(grid(p.x), grid(p.z));
                if (c.reserved || c.blocked || c.opening < room || c.bank < room + 3 || c.brook < room ||
                    c.slope > (site == Bones ? .54f : .19f)) continue;
                float d = distanceToPath(l, p.x, p.z);
                if (d < room + 3) continue;
                bool free = true;
                for (auto& m : l.landmarks)
                    if (len(p.x - m.site.x, p.z - m.site.z) < 82) free = false;
                for (int u = -int(room); u <= room && free; u += 2)
                    for (int v = -int(room); v <= room; v += 2) {
                        auto& soil = l.cell(grid(p.x) + u, grid(p.z) + v);
                        if (soil.blocked || soil.reserved || (site != Bones && soil.slope > .29f)) free = false;
                    }
                if (!free) continue;
                float fit = roll(rng) - .055f * d - 3 * c.slope;
                if (site == Camp) fit -= .07f * c.bank;
                if (site == Field || site == Ring) fit -= c.forest + .04f * c.opening;
                if (site == Elder) fit -= .14f * c.opening;
                if (site == Statue) fit += .43f * (c.y - p.y) + .11f * c.y;
                if (site == Grave) fit += c.forest;
                if (site == Bones) {
                    float relief = 0;
                    for (int a = -20; a <= 20; a += 4)
                        for (int b = -20; b <= 20; b += 4)
                            relief = max(relief, l.cell(grid(p.x) + a, grid(p.z) + b).rock);
                    if (relief < 6) continue;
                    fit += .25f * relief;
                }
                if (fit > score) {
                    best = {p.x, l.height(p.x, p.z), p.z};
                    score = fit;
                }
            }
            if (score < -1e5f) continue;
            float x = best.x, z = best.z, yaw = angle();
            reserve(x, z, room);
            l.landmarks.push_back({names[site], best});
            switch (site) {
                case Camp:
                    track(l, x, z, 2.2f, .84f);
                    put(pit, x, z, yaw, 1.55f);
                    put(ash, x, z, yaw, 1.46f);
                    put(firewood, x, z, yaw, 1.3f);
                    put(tripod, x, z, yaw, 1.74f, .1f);
                    put(basket, x + 1.38f, z + .62f, yaw, 1.25f);
                    put(woodpile, x - 1.94f, z + 1.64f, .25f, 2.3f);
                    put(stake, x - 2.32f, z + 1.37f, yaw, .9f);
                    put(stick, x - 2.28f, z + 1.81f, yaw, .74f);
                    put(logSmall, x, z - 2.38f, .09f, .39f, .19f);
                    put(logBroken, x + 2.72f, z, 1.41f, .34f, .18f);
                    break;
                case Field:
                    for (int side = 0; side < 4; ++side) {
                        float a = 1.570796f * side, dx = steady::cos(a), dz = -steady::sin(a);
                        for (int j = 0; j < 5; ++j) {
                            float t = (j - 2) * 2.4f;
                            float u = x + dx * t - dz * 6, v = z + dz * t + dx * 6;
                            if (rng.chance(34) || (side == 0 && j == 2))
                                put(post, u + 1.14f * dx, v + 1.14f * dz, a, .97f, .17f);
                            else
                                put(rng.chance(63) ? rail : halfRail, u, v, a, 1, .16f);
                            clump(j % 2 ? straw : honey, u, v, 4, 1.8f, 1.23f);
                        }
                    }
                    put(gate, x - 1.7f, z + 6.31f, -.62f, .68f, .22f);
                    for (int j = 0; j < 7; ++j)
                        clump(straw, x + roll(rng, -4, 4), z + roll(rng, -4, 4), 8, 2.4f, 1.51f);
                    break;
                case Grave:
                    put(graveBase, x, z, yaw, 1.25f);
                    put(gravePost, x, z, yaw, 1, .2f, 1, 0);
                    if (put(plaque, x, z, yaw, 1.6f, .1f, 1, 0, Mounted))
                        l.props.back().centre = {x + .104f * steady::sin(yaw), best.y + 1.47f, z + .104f * steady::cos(yaw)};
                    for (int i = 1; i <= 5; ++i)
                        put(flat, x + .4f * i * steady::sin(yaw), z + .4f * i * steady::cos(yaw), yaw, .49f, .29f, .6f);
                    clump(fern, x + .64f, z, 4, 1.3f, .75f);
                    break;
                case Bones:
                    track(l, x, z, 1.31f, .74f);
                    put(skull, x, z, yaw, 2);
                    for (int i = 1; i <= 5; ++i) {
                        put(spine, x + i * .17f, z, yaw, 1.74f);
                        put(i % 2 ? leg : arm, x + i * .21f, z + (i % 2 ? -.42f : .34f), angle(), 1.85f);
                    }
                    break;
                case Statue:
                    {
                        const Point p = l.route.path[l.cell(grid(x), grid(z)).step];
                        put(statue, x, z, steady::atan2(p.x - x, p.z - z), .57f, .12f, 1, 0);
                    }
                    clump(ground, x + 1, z, 7, 2.2f, 1);
                    break;
                case Ring:
                    for (int i = 0; i < 10; ++i) {
                        float a = yaw + i * .62832f;
                        put(models[i % 3 ? Pillar : MossPillar], x + 5 * steady::cos(a), z - 5 * steady::sin(a),
                            a, roll(rng, .29f, .44f), .26f, i == 4 ? .49f : 1.32f, .13f);
                        float u = x + 5.64f * steady::cos(a + .14f), v = z - 5.64f * steady::sin(a + .14f);
                        if (i % 3) clump(i % 2 ? straw : honey, u, v, 6, 1.3f, 1.12f);
                        if (i % 2) put(rubble, u, v, a, .67f, .23f);
                    }
                    break;
                case Elder:
                    best.y -= .21f;
                    l.objects.push_back({Tree, 1, best, .83f, trees[1].crown * .83f, trees[1].height * .83f, 0, 1, 1, false});
                    l.cells[at(grid(x), grid(z))].trunk = true;
                    for (int i = 0; i < 5; ++i) {
                        float a = i * 1.2566f;
                        put(root, x + 1.8f * steady::sin(a), z + 1.8f * steady::cos(a), a, .87f, .26f);
                    }
                    break;
            }
        }
    }

    // Places nobody made, met on the walk: old giants, a windthrow, a glade, a boulder field, a dead stand, a hollow of ferns
    void wild() {
        enum Site { Giants,
                    Windthrow,
                    Glade,
                    Boulders,
                    Snags,
                    Hollow };
        static const char* const names[] = {"Old giants", "Windthrow", "Glade", "Boulder field", "Dead stand", "Fern hollow"};
        static const float rooms[] = {17, 17, 15, 14, 12, 10};
        int order[] = {Giants, Windthrow, Glade, Boulders, Snags, Hollow, Giants, Boulders, Hollow};
        for (int k = 8; k > 0; --k) std::swap(order[k], order[rng.range(0, k)]);
        const int count = rng.range(6, 9);
        for (int site : order) {
            if (int(l.landmarks.size()) >= count) break;
            if (!l.baked && (site == Giants || site == Snags)) continue;
            const float room = rooms[site];
            Point best{};
            float score = -1e6f;
            for (int j = 0; j < 1500; ++j) {
                const int from = rng.range(17, int(l.route.path.size()) - 18);
                const Point p = beside(l, from, roll(rng, room * .7f + 5, room + 34) * (rng.chance(50) ? 1 : -1));
                if (max(std::abs(p.x), std::abs(p.z)) > wall - 12) continue;
                auto& c = l.cell(grid(p.x), grid(p.z));
                if (c.reserved || c.blocked || c.opening < 5 || c.bank < room * .6f || c.brook < 5 || c.slope > .42f) continue;
                const float d = distanceToPath(l, p.x, p.z);
                if (d < room * .55f + 3) continue;
                bool free = true;
                for (auto& m : l.landmarks)
                    if (len(p.x - m.site.x, p.z - m.site.z) < 62) free = false;
                if (!free) continue;
                int bad = 0, all = 0;
                for (int u = -int(room); u <= room; u += 3)
                    for (int v = -int(room); v <= room; v += 3) {
                        auto& soil = l.cell(grid(p.x) + u, grid(p.z) + v);
                        ++all;
                        bad += soil.blocked || soil.reserved || soil.slope > .6f || soil.bank < 1;
                    }
                if (bad * 5 > all) continue;
                float fit = roll(rng) - .035f * d - 2 * c.slope;
                if (site == Giants || site == Windthrow || site == Hollow || site == Glade) fit += 1.6f * c.forest;
                if (site == Hollow) fit += 1.4f * c.wet;
                if (site == Boulders) fit += .8f * c.slope + .5f * (1 - c.forest);
                if (site == Snags) fit += .5f * c.wet + .4f * c.forest;
                if (fit > score) best = {p.x, l.height(p.x, p.z), p.z}, score = fit;
            }
            if (score < -1e5f) continue;
            const float x = best.x, z = best.z, yaw = angle();
            l.landmarks.push_back({names[site], best});
            // (a ragged edge and trees up to it, not a mown circle)
            auto open = [&](float radius) {
                const int r = int(radius + 6);
                for (int v = -r; v <= r; ++v)
                    for (int u = -r; u <= r; ++u) {
                        const int a = std::clamp(grid(x) + u, -H, H - 1), b = std::clamp(grid(z) + v, -H, H - 1);
                        const float d = len(a - x, b - z) + 4 * noise(float(a), float(b), 9, l.key + 74);
                        auto& c = l.cells[at(a, b)];
                        if (d < radius) c.reserved = true;
                        c.forest *= smooth(.45f * radius, radius + 1, d);
                    }
            };
            auto spot = [&](float lo, float hi) {
                const float a = angle(), d = hi * std::sqrt(roll(rng, sq(lo / hi), 1));
                return Point{x + d * steady::cos(a), 0, z - d * steady::sin(a)};
            };
            auto grow = [&](int model, Point p, float scale) {
                auto& c = l.cell(grid(p.x), grid(p.z));
                if (c.blocked || c.trunk || c.slope > .7f || c.bank < 4 || c.brook < 3 || c.opening < 4 || distanceToPath(l, p.x, p.z) < 4.8f + trees[model].trunk * scale) return false;
                const float turn = .5f * angle();
                l.objects.push_back({Tree, model, {p.x, l.height(p.x, p.z) - .25f, p.z}, scale, trees[model].crown * scale, trees[model].height * scale, steady::sin(turn), steady::cos(turn), roll(rng, .84f, 1), false});
                for (int v = -1; v <= 1; ++v)
                    for (int u = -1; u <= 1; ++u) l.cells[at(grid(p.x) + u, grid(p.z) + v)].reserved = true;
                l.cells[at(grid(p.x), grid(p.z))].trunk = true;
                return true;
            };
            const bool firs = roll(rng) < sat(.3f + l.look.fir);
            switch (site) {
                case Giants: {  // three to five far older than the wood round them, roots over the ground, their young beneath
                    const int n = rng.range(3, 5);
                    for (int k = 0; k < n; ++k) {
                        const float a = yaw + 6.2832f * k / n + roll(rng, -.3f, .3f), d = k ? roll(rng, 8, 13) : 1.5f, s = firs ? roll(rng, 1.05f, 1.35f) : roll(rng, .52f, .74f);
                        const Point p{x + d * steady::cos(a), 0, z - d * steady::sin(a)};
                        if (!grow(firs ? 4 : 1, p, s)) continue;
                        const float girth = trees[firs ? 4 : 1].trunk * s;
                        for (int i = 0; i < 4; ++i) {
                            const float b = a + 1.5708f * i + roll(rng, -.4f, .4f), e = girth + roll(rng, .7f, 1.1f);
                            put(i % 2 ? root : rootRot, p.x + e * steady::sin(b), p.z + e * steady::cos(b), b, roll(rng, .5f, .8f), .27f, .8f);
                            clump(rng.chance(50) ? fern : fernTall, p.x + (e + 2) * steady::sin(b + .6f), p.z + (e + 2) * steady::cos(b + .6f), 3, 1.5f, .8f);
                        }
                    }
                    const Point p = spot(3, 9);
                    put(l.cell(grid(x), grid(z)).wet > .45f ? logMoss : logRot, p.x, p.z, angle(), roll(rng, .3f, .42f), .29f);
                    break;
                }
                case Windthrow: {  // one storm laid them all one way
                    open(room);
                    for (int k = 0; k < 9; ++k) {
                        const Point p = spot(0, room);
                        const float a = yaw + roll(rng, -.28f, .28f), s = roll(rng, .24f, .44f), r = .47f * logMoss.depth * s;
                        const bool moss = rng.chance(55);
                        if (!put(k % 3 == 2 ? (moss ? logSmall : logBroken) : moss ? logMoss : logRot, p.x, p.z, a, k % 3 == 2 ? roll(rng, .6f, .9f) : s, .28f)) continue;
                        const float u = p.x + r * steady::cos(a), v = p.z - r * steady::sin(a);
                        if (k % 3 != 2) put(moss ? root : rootRot, u, v, a + 1.57f, roll(rng, .55f, .75f), .24f, 1.6f);
                        clump(rng.chance(50) ? fern : ground, p.x + 1.5f, p.z - 1, 4, 2, .8f);
                        clump(rng.chance(50) ? models[Young] : models[Sapling], u - 2, v + 2, 3, 2.4f, firs ? .8f : 1.7f);
                    }
                    for (int k = 0; k < 4; ++k) {
                        const Point p = spot(4, room);
                        put(k % 2 ? stump : stumpRot, p.x, p.z, angle(), roll(rng, .2f, .34f), .15f, .75f, .1f);
                    }
                    for (int k = 0; k < 10; ++k) {
                        const Point p = spot(0, room);
                        put(k % 2 ? bough : snapped, p.x, p.z, angle(), roll(rng, .3f, .7f), .16f);
                    }
                    break;
                }
                case Glade: {  // sun on the ground: flowers (flowers()), one old trunk, saplings along the edge
                    open(room);
                    put(logMoss, x + roll(rng, -4, 4), z + roll(rng, -4, 4), yaw, roll(rng, .3f, .42f), .3f);
                    if (rng.chance(60)) put(models[MossBoulder], x + roll(rng, -7, 7), z + roll(rng, -7, 7), angle(), roll(rng, .4f, .8f), .3f, .8f, .4f);
                    for (int k = 0; k < 9; ++k) {
                        const Point p = spot(room * .75f, room + 2);
                        clump(k % 3 == 0 ? models[Sapling] : k % 3 == 1 ? honey : fernTall, p.x, p.z, 4, 2.2f, k % 3 == 0 ? 1.8f : 1);
                    }
                    break;
                }
                case Boulders: {  // let down by the ice, half in the ground, the small ones round the large
                    open(room * .8f);
                    for (int k = 0; k < 17; ++k) {
                        const Point p = k ? spot(2, room) : Point{x, 0, z};
                        const float s = k == 0 ? 1 : k < 5 ? roll(rng, .42f, .8f) : roll(rng, .2f, .42f);
                        const bool dressed = k % 3 == 0 ? put(craglet, p.x, p.z, angle(), s * .62f, .28f, roll(rng, .75f, 1), .6f)
                                                        : put(models[MossBoulder], p.x, p.z, angle(), s * 1.25f, .29f, roll(rng, .7f, 1), .5f);
                        if (!dressed) continue;
                        for (int i = 0; i < 3; ++i) {
                            const float a = angle(), d = 3.4f * s + roll(rng, .2f, 1.6f);
                            put(i ? flat : pebble, p.x + d * steady::cos(a), p.z - d * steady::sin(a), angle(), roll(rng, .25f, .6f), .29f);
                        }
                        clump(rng.chance(50) ? fern : straw, p.x + 2.6f * s, p.z + 1.9f * s, 3, 1.4f, .85f);
                    }
                    break;
                }
                case Snags: {  // drowned or burnt long ago, still standing
                    const int n = rng.range(4, 7);
                    for (int k = 0; k < n; ++k) grow(firs ? 5 : 2, spot(1, room), firs ? roll(rng, .45f, .75f) : roll(rng, .5f, .85f));
                    for (int k = 0; k < 5; ++k) {
                        const Point p = spot(1, room);
                        if (k < 2) put(snag, p.x, p.z, angle(), roll(rng, .2f, .36f), .15f, .85f, .1f);
                        else put(k % 2 ? logBroken : stumpRot, p.x, p.z, angle(), k % 2 ? roll(rng, .5f, .8f) : .3f, .18f, .8f);
                        clump(k % 2 ? straw : fern, p.x + 1.4f, p.z, 5, 1.8f, 1);
                    }
                    break;
                }
                case Hollow: {  // ferns to the waist, a mossy trunk under them
                    put(logMoss, x, z, yaw, roll(rng, .28f, .4f), .3f);
                    for (int k = 0; k < 24; ++k) {
                        const Point p = spot(1, room);
                        clump(k % 4 ? fernTall : fern, p.x, p.z, 5, 2, roll(rng, .8f, 1.15f));
                    }
                    const Point p = spot(3, room);
                    put(stump, p.x, p.z, angle(), .32f, .16f, .8f, .1f);
                    break;
                }
            }
        }
    }

    void banks() {
        for (auto& b : l.brooks) {
            bool crossed = false;
            for (int i = 1; i < int(b.bed.size()); ++i) {
                auto a = b.bed[i - 1], p = b.bed[i];
                float dx = p.x - a.x, dz = p.z - a.z, yaw = steady::atan2(-dx, dz);
                float nx = steady::cos(yaw), nz = -steady::sin(yaw);
                float x = .5f * (a.x + p.x), z = .5f * (a.z + p.z);
                if (!crossed && i > 2 && i <= b.wet && b.width(i) < 1 && b.width(i - 1) < 1) {
                    crossed = put(logSmall, x, z, yaw, .58f, .2f, .66f, 1, Span);
                    if (crossed) put(rootRot, x - 3 * nx, z - 3 * nz, yaw - 1.57f, .42f, .24f);
                }
                float side = rng.chance(50) ? 1.f : -1.f;
                for (int j = 0; j < 8; ++j) {
                    float t = roll(rng), d = mix(b.width(i - 1), b.width(i), t);
                    float off = (j % 2 ? side : -side) * (d + roll(rng, -.22f, .8f));
                    float u = a.x + dx * t + nx * off, v = a.z + dz * t + nz * off;
                    if (!j)
                        put(darkRubble, u, v, angle(), roll(rng, .23f, .47f), .27f);
                    else if (j == 1)
                        put(flat, u, v, angle(), roll(rng, .33f, .74f), .3f);
                    else
                        put(pebble, u, v, angle(), roll(rng, .25f, .78f), .25f);
                }
                const float fall = (p.y - a.y) / max(.1f, len(dx, dz));
                for (int j = 0; fall > .13f && j < 2 + int(4 * min(1.f, fall)); ++j) {  // a steep stretch breaks over stones
                    float t = roll(rng), w = mix(b.width(i - 1), b.width(i), t), off = roll(rng, -1, 1) * w;
                    put(j % 3 ? pebble : flat, a.x + dx * t + nx * off, a.z + dz * t + nz * off, angle(), j % 3 ? roll(rng, .35f, .8f) : roll(rng, .2f, .42f), .27f);
                }
                float d = -side * (b.width(i) + 1.15f);
                clump(rng.chance(45) ? rush : fernTall, x + nx * d, z + nz * d, 6, 1.76f, .98f);
                if (rng.chance(57)) clump(fern, x - nx * d, z - nz * d, 3, 1.2f, .76f);
            }
        }
        // Along every shore, 5 to 12 m apart
        auto edges = shoreline(l, 365);
        for (int i = int(edges.size()) - 1; i > 0; --i) std::swap(edges[i], edges[rng.range(0, i)]);
        vector<uint8_t> near(N / 8 * (N / 8));
        int dressed = 0;
        for (auto& e : edges) {
            auto& taken = near[(grid(e.z) + H) / 8 * (N / 8) + (grid(e.x) + H) / 8];
            if (taken) continue;
            taken = 1;
            if (++dressed > 420) break;
            const float x = e.x + 1.7f * e.nx, z = e.z + 1.7f * e.nz, tangent = steady::atan2(-e.nx, -e.nz);  // (yaw of a thing lying along the edge)
            const float bar = l.cell(grid(x), grid(z)).bar;
            auto inland = [&](float d, float side) { return Point{x + d * e.nx - side * e.nz, 0, z + d * e.nz + side * e.nx}; };
            if (bar < -.28f) {
                put(root, x, z, tangent + 1.57f, .68f, .27f);
                Point p = inland(-1, 0);
                put(rng.chance(23) ? drift : driftSmall, p.x, p.z, tangent, .42f, .22f);
                for (int j = 0; j < 3; ++j) {
                    p = inland(0, roll(rng, -3, 3));
                    put(twig, p.x, p.z, tangent + roll(rng, -.5f, .5f), .54f, .14f);
                }
            } else if (bar > .27f || rng.chance(int(40 * l.look.beach))) {
                Point p = inland(1, 0);
                const float sandy = l.sandy(grid(p.x), grid(p.z));  // (sand: a stone here and there, more driftwood)
                if (sandy < .4f) put(rubble, p.x, p.z, tangent, .83f, .22f);
                for (int j = 0; j < (sandy < .4f ? 7 : 1); ++j) {
                    p = inland(roll(rng, 0, 5), roll(rng, -3, 3));
                    put(flat, p.x, p.z, angle(), roll(rng, .17f, .57f), .23f);
                }
                if (rng.chance(sandy < .4f ? 22 : 38)) put(driftSmall, inland(3, 0).x, inland(3, 0).z, tangent + roll(rng, -.3f, .3f), roll(rng, .3f, .55f), .2f);
            }
            for (int j = 0; j < 1 + int(3 * l.look.reeds); ++j) {
                const Point p = inland(2, j ? roll(rng, -4, 4) : 0);
                clump(rng.chance(50) ? straw : rush, p.x, p.z, 5, 2, 1.24f);
            }
            if (rng.chance(int(34 * l.look.shoreRocks))) {
                const Point p = inland(-1.7f - roll(rng, 3, 7), 0);
                auto& c = l.cell(grid(p.x), grid(p.z));
                if (c.bank < 0 && c.y > c.water - .9f) {
                    put(models[MossBoulder], p.x, p.z, angle(), roll(rng, .36f, .83f), .28f, .91f, .37f);
                    put(flat, p.x + e.nx, p.z + e.nz - 1.3f, angle(), 1.1f, .25f);
                }
            }
        }
    }

    void path() {
        const int n = int(l.route.path.size());
        auto fromFord = [&](int i) {
            float d = 1e3f;
            for (auto& f : l.route.fords) d = min(d, std::abs(float(i - f.at)) - f.half);
            return d;
        };
        Point prev = l.route.path.front();
        for (int i = 0; i < n; ++i) {
            Point p = beside(l, i, smooth(2, 16, fromFord(i)) * (1.15f * noise(float(i), 0, 10, l.key + 62) + .31f * noise(float(i), 0, 4, l.key + 63)));
            float width = .8f + .2f * noise(p.x, p.z, 13, l.key + 64);
            width += .56f * (1 - smooth(-4, 5, l.cell(grid(p.x), grid(p.z)).opening));
            for (int j = 1; j <= 4; ++j)
                track(l, mix(prev.x, p.x, j * .25f), mix(prev.z, p.z, j * .25f), width, 1);
            prev = p;
            if (rng.chance(18) && fromFord(i) > 10) {
                const Point q = beside(l, i, (rng.chance(50) ? 1.f : -1.f) * roll(rng, 3.2f, 4.9f));
                clump(rng.chance(49) ? weed : straw, q.x, q.z, 4, 1.5f, 1.2f);
                if (rng.chance(42)) put(rubble, q.x, q.z, angle(), roll(rng, .19f, .37f), .27f);
            }
        }
        // Fainter tracks of animals that leave it
        for (int i = 0; i < 10; ++i) {
            const int from = 20 + i * (n - 60) / 10 + rng.range(0, 30);
            if (fromFord(from) < 28) continue;
            const Point p = l.route.path[from], dir = heading(l, from);
            const float side = rng.chance(50) ? 1.f : -1.f, lean = roll(rng, -1, 1);
            for (int j = 0; j < 152; ++j) {
                const float d = j * .5f, w = d * lean + 5 * noise(d, float(from), 18, l.key + 65) * smooth(0, 13, d);
                const float u = p.x - dir.z * side * d + dir.x * w, v = p.z + dir.x * side * d + dir.z * w;
                if (max(std::abs(u), std::abs(v)) > wall) break;
                auto& c = l.cell(grid(u), grid(v));
                if (c.slope > .68f || c.bank < 1 || c.rock > 0) break;
                track(l, u, v, .51f, .64f * (1 - smooth(28, 76, d)));
            }
        }
        // Flat treads barely proud of the water, leaving a wading lane on either side.
        for (auto& f : l.route.fords) {
            const int count = max(1, grid(f.half / .97f));
            for (int i = -count; i <= count; ++i) {
                const float t = f.at + i * f.half / count;
                const int a = std::clamp(int(t), 0, n - 2);
                const Point p = l.route.path[a], q = l.route.path[a + 1], dir = heading(l, a);
                const float off = roll(rng, -.18f, .18f), x = mix(p.x, q.x, t - a) - dir.z * off, z = mix(p.z, q.z, t - a) + dir.x * off;
                auto& c = l.cell(grid(x), grid(z));
                if (c.bank > 1) continue;
                float size = roll(rng, .39f, .47f);
                float h = (c.water + roll(rng, .085f, .13f) - l.height(x, z)) / .78f;
                if (h < .1f) continue;
                put(flat, x, z, roll(rng, -.39f, .39f), size, .22f, h / (size * flat.height), 0, Tread);
            }
        }
        // The outside of the sharpest turn in each reach gets a few set stones.
        for (int i = 20; i + 90 < n; i += 100) {
            float best = 0;
            Point site{}, dir{};
            for (int j = i; j < i + 68; ++j) {
                auto &a = l.route.path[j - 12], &b = l.route.path[j + 12];
                Point p = l.route.path[j];
                const float tx = a.x + b.x - 2 * p.x, tz = a.z + b.z - 2 * p.z, turn = len(tx, tz);
                if (turn < .5f) continue;
                p.x -= 4.8f * tx / turn;
                p.z -= 4.8f * tz / turn;
                auto& c = l.cell(grid(p.x), grid(p.z));
                if (c.opening > 2 && c.bank > 4 && turn > best && distanceToPath(l, p.x, p.z) > 3.9f) {
                    best = turn;
                    site = p;
                    dir = heading(l, j);
                }
            }
            if (best < .7f) continue;
            for (int j = -1; j <= 1; ++j)
                put(pebble, site.x + j * .52f * dir.x, site.z + j * .52f * dir.z + roll(rng, -.17f, .17f), angle(), j ? .57f : 1.03f, .28f, j ? 1.f : 1.6f);
        }
    }
};

static void place(Land& l) {
    Random r({l.seed}, mapgen::kStreamDress);
    // Random sequential inhibition with an 8 m spatial index, no row or tile boundaries.
    vector<vector<int>> buckets(128 * 128);
    auto add = [&](Kind kind, int model, float x, float z, float scale, float radius, float height, bool far, float tint) {
        float u = roll(r, -1, 1), v = roll(r, -1, 1);
        while (u * u + v * v > 1 || u * u + v * v < .001f) {
            u = roll(r, -1, 1);
            v = roll(r, -1, 1);
        }
        float mag = len(u, v);
        float sink = kind == Tree ? .21f : .10f;
        l.objects.push_back({kind, model, {x, l.height(x, z) - sink, z}, scale, radius, height, u / mag, v / mag, tint, far});
    };
    // Leave room for 4,000 rocks, 25,000 small objects and the water boxes.
    int parts = 0;
    for (int i = 0, placed = 0; i < 118000 && placed < 13700 && parts < 39800; ++i) {
        float x = roll(r, -506, 506), z = roll(r, -506, 506);
        const auto& c = l.cell(grid(x), grid(z));
        if (c.blocked || c.reserved || c.wear > .2f || c.slope > .83f || c.bank < 4 || c.brook < 2 || c.opening < 2 || c.trail < 4 || l.shoreSand(grid(x), grid(z)) > .5f || c.drift > .7f) continue;
        bool lone = c.forest < .35f;
        // (in the open: copses, with single trees of any age between them, not one young tree every so often)
        const float copse = smooth(.34f, .62f, noise(x, z, 34, l.key + 75));
        if (roll(r) > c.forest * .97f + .0009f + .07f * copse * (1 - c.stone) + .016f * (1 - smooth(5, 15, c.bank))) continue;
        int a = int(x + 512) / 8, b = int(z + 512) / 8;
        bool free = true;
        bool large = !c.ledge && roll(r) < l.look.old * (lone ? 1.3f : 1);
        bool young = !large && r.chance(23);
        float spacing = large ? 9.3f : young ? 4.6f
                                             : roll(r, 5.8f, 7.7f);
        for (int j = max(0, b - 2); j <= min(127, b + 2); ++j)
            for (int k = max(0, a - 2); k <= min(127, a + 2); ++k)
                for (int n : buckets[j * 128 + k]) {
                    auto p = l.objects[n].foot;
                    float room = l.objects[n].height > 20 ? 9.f : l.objects[n].height > 13 ? 6.4f
                                                                                           : 4.8f;
                    // (two old broad crowns keep apart: grown into each other they were the dearest view there is for the light rays)
                    if (large && l.objects[n].kind == Tree && l.objects[n].model == 1) room = 14;
                    if (sq(p.x - x) + sq(p.z - z) < sq(max(spacing, room))) free = false;
                }
        if (!free) continue;
        float distance = distanceToPath(l, x, z);
        if (distance < 4.8f) continue;
        // (players walk anywhere up to the wall, not only near the route: crowns without trunks hung in the air there)
        bool far = l.baked ? max(std::abs(x), std::abs(z)) > wall + 60 : distance > 172;
        float crest = 4 * c.y - l.height(x + 16, z) - l.height(x - 16, z) - l.height(x, z + 16) - l.height(x, z - 16);
        float cold = smooth(35, 99, c.y - c.low + 23 * smooth(3, 19, crest));
        bool fir = roll(r) < sat(cold + l.look.fir) * (.42f + .52f * smooth(-.15f, .68f, noise(x, z, 84, l.key + 48)) + .5f * max(0.f, l.look.fir));
        int model = fir ? (large ? 4 : 3) : (large ? 1 : 0);
        if (fir && roll(r) < l.look.pine) model = 6;  // pine
        if (!far && !lone && r.chance(c.ledge ? 28 : 2 + int(60 * l.look.dead))) model = fir ? 5 : 2;
        float scale = model == 1 ? roll(r, .35f, .49f) : model == 4 ? roll(r, .63f, .89f)
                                                                    : roll(r, .72f, 1.24f);
        if (model >= 5) scale = large ? .72f : roll(r, .44f, .64f);
        if (c.ledge || young) scale *= .64f;
        else if (lone) scale *= roll(r, .7f, 1.1f);
        float height = trees[model].height * scale, radius = trees[model].crown * scale;
        if (!l.baked) {
            model = fir ? Young : distance < 68 ? Deciduous
                              : large           ? Short
                              : far             ? Bush
                                                : Small;
            if (model == Short) height *= .69f;
            scale = height / models[model].height;
            radius = models[model].width * scale * .5f;
        }
        buckets[b * 128 + a].push_back(int(l.objects.size()));
        add(Tree, model, x, z, scale, radius, height, far, roll(r, .83f, 1.08f));
        parts += !l.baked ? 1 : far ? 2
                                    : int(trees[model].parts.size()) - 1;
        l.cells[at(grid(x), grid(z))].trunk = true;
        ++placed;
    }
    for (int i = 0; i < 74000; ++i) {
        float x = roll(r, -470, 470), z = roll(r, -470, 470);
        const auto& c = l.cell(grid(x), grid(z));
        if (c.blocked || c.reserved || c.trunk || c.wear > .2f || c.opening < 3 || c.trail < 5 || c.bank < 1.5f || c.slope > .65f) continue;
        float sun = l.cell(grid(x + 5), grid(z + 5)).forest;
        float edge = sat(l.cell(grid(x - 5), grid(z - 5)).forest - sun);
        edge *= smooth(-.53f, .24f, noise(x, z, 16, l.key + 88));
        float pocket = c.ledge ? .45f : .17f * c.runoff;
        // (scrub round the copses and in patches of its own on open slopes)
        pocket += .10f * smooth(.2f, .6f, noise(x, z, 34, l.key + 75)) + .16f * smooth(.42f, .7f, noise(x, z, 19, l.key + 76)) * (1 - c.forest);
        if (l.sea) pocket += .20f * smooth(.08f, .3f, c.drift) * smooth(.8f, .45f, c.drift);  // (between the dunes and the wood)
        if (roll(r) > .85f * edge + .006f * c.forest + .19f * (1 - smooth(6, 15, c.bank)) + pocket + .002f) continue;
        int id = r.chance(25) ? Sapling : r.chance(60) ? Bush : Short;
        float scale = id == Sapling ? roll(r, .8f, 2.3f) : roll(r, .29f, .75f);
        float radius = models[id].width * scale * .5f;
        if (c.bank < radius + 1 || c.brook < radius || distanceToPath(l, x, z) < radius + 3.2f || l.shoreSand(grid(x), grid(z)) > .3f || c.drift > .72f) continue;
        add(Shrub, id, x, z, scale, radius, models[id].height * scale, false, roll(r, .68f, .96f));
    }
}

// Old roots lift a broad collar of soil. Do this after tree spacing but
// before dressing the forest floor. Keep existing props and water untouched.
static void rootMounds(Land& l) {
    vector<uint8_t> occupied(N * N);
    for (auto& o : l.props) {
        int r = int(o.radius + 2);
        for (int z = grid(o.centre.z) - r; z <= grid(o.centre.z) + r; ++z)
            for (int x = grid(o.centre.x) - r; x <= grid(o.centre.x) + r; ++x)
                occupied[at(x, z)] = 1;
    }
    for (auto& o : l.objects) {
        if (o.kind != Tree || o.height < 18 || o.distant) continue;
        int x = grid(o.foot.x), z = grid(o.foot.z);
        auto& c = l.cell(x, z);
        if (c.slope < .12f || c.bank < 10 || c.brook < 8 || c.opening < 7 || c.trail < 11) continue;
        float old[9][9];
        bool ok = true;
        for (int j = -4; j <= 4; ++j)
            for (int i = -4; i <= 4; ++i) {
                int k = at(x + i, z + j);
                auto& soil = l.cells[k];
                if (soil.blocked || occupied[k]) ok = false;
                old[j + 4][i + 4] = soil.y;
                float rise = min(.54f, o.height * .017f) * smooth(3.8f, .5f, len(float(i), float(j)));
                soil.y += std::floor(rise * 160) / 160;
            }
        // The changed cells and their one-cell rim must still drain strictly
        // downhill until they reach unmodified ground (including on flats).
        for (int j = -4; j <= 4 && ok; ++j)
            for (int i = -4; i <= 4; ++i) {
                float y = l.cell(x + i, z + j).y;
                bool drains = false;
                for (int b = -1; b <= 1; ++b)
                    for (int a = -1; a <= 1; ++a)
                        if (l.cell(x + i + a, z + j + b).y < y) drains = true;
                if (!drains) ok = false;
            }
        if (!ok)
            for (int j = -4; j <= 4; ++j)
                for (int i = -4; i <= 4; ++i)
                    l.cells[at(x + i, z + j)].y = old[j + 4][i + 4];
    }
    for (auto& o : l.objects)
        if (o.kind == Tree || o.kind == Shrub)
            o.foot.y = l.height(o.foot.x, o.foot.z) - (o.kind == Tree ? .21f : .10f);
}

// A colony owns its entire footprint, including a thin buffer. Keep a single
// species through all of its lobes, even after mask filtering at load time.
static void flowers(Land& l) {
    Random rng({l.seed}, mapgen::kStreamColour);
    vector<uint8_t> taken(N * N);
    for (int i = 0; i < int(5600 * l.look.flowers); ++i) {
        int x = rng.range(-400, 400), z = rng.range(-400, 400);
        if (i < int(l.landmarks.size()) * 3) {
            auto& m = l.landmarks[i / 3];
            if (std::string(m.name) != "Glade") continue;
            x = grid(m.site.x) + rng.range(-8, 8);
            z = grid(m.site.z) + rng.range(-8, 8);
        } else if (i < 480) {
            const Point p = beside(l, rng.range(0, int(l.route.path.size()) - 1), float(rng.range(-54, 54)));
            x = grid(p.x);
            z = grid(p.z);
        }
        if (taken[at(x, z)] || l.masks[Grass][at(x, z)] < 125 || l.weight[3 * at(x, z)] < 150) continue;
        int pick = rng.range(0, 99);
        Layer colour = !l.baked || pick > 85 ? Bloom : pick < 38 ? Yellow
                                                   : pick < 70   ? White
                                                   : pick < 82   ? Pink
                                                                 : Seed;
        float a = roll(rng, 0, 3.14f), cs = steady::cos(a), sn = steady::sin(a);
        float r = roll(rng, 9, 29), w = roll(rng, .23f, .58f) * r;
        int pad = int(1.45f * r + 4);
        for (int v = -pad; v <= pad; ++v)
            for (int u = -pad; u <= pad; ++u) {
                int j = at(x + u, z + v);
                if (taken[j]) continue;
                float d = len((u * cs + v * sn) / r, (v * cs - u * sn) / w);
                if (d > 1.39f + 2 / w) continue;
                taken[j] = 1;
                if (d > 1.39f) continue;
                auto& c = l.cells[j];
                float f = noise(float(x + u), float(z + v), 5, l.key + 54);
                float density = smooth(.98f, .23f, d + .39f * f) * smooth(-.8f, .2f, f);
                density *= smooth(1, 5, c.opening) * smooth(2, 5, c.trail) * (1 - c.wear);
                l.masks[colour][j] = uint8_t(.8f * density * l.masks[Grass][j]);
            }
    }
    // Between them single ones all over the open grass, one kind here and another there
    if (!l.baked) return;
    const Layer kinds[] = {Yellow, White, Pink, Bloom};
    for (int z = -430; z <= 430; ++z)
        for (int x = -430; x <= 430; ++x) {
            const int i = at(x, z);
            auto& c = l.cells[i];
            if (l.masks[Grass][i] < 110 || l.weight[3 * i] < 140) continue;
            const float room = (.35f + .65f * smooth(-.5f, .5f, noise(float(x), float(z), 5, l.key + 60))) * smooth(2, 5, c.trail) * (1 - c.wear) * min(1.f, .45f + .5f * l.look.flowers);
            for (int k = 0; k < 4; ++k) {
                const float here = smooth(-.15f, .55f, noise(float(x), float(z), 38, l.key + 61 + k));
                auto& mask = l.masks[kinds[k]][i];
                mask = max(mask, uint8_t((k < 2 ? .17f : .11f) * here * room * l.masks[Grass][i]));
            }
        }
}

// RGB is grass / exposed rock / leaf litter. The balance is bank rubble.
static void paint(Land& l) {
    l.colour.resize(N * N * 3);
    l.weight.resize(N * N * 3);
    for (auto& v : l.masks) v.resize(N * N);
    vector<float> shade(N * N);
    for (auto& o : l.objects)
        if (o.kind == Tree) {
            int r = int(o.radius + 3);
            for (int z = max(-512, grid(o.foot.z) - r); z <= min(511, grid(o.foot.z) + r); ++z)
                for (int x = max(-512, grid(o.foot.x) - r); x <= min(511, grid(o.foot.x) + r); ++x) {
                    float& v = shade[at(x, z)];
                    v = max(v, 1 - smooth(.15f, 1.12f, len(x - o.foot.x, z - o.foot.z) / o.radius));
                }
        }
    for (int z = -H; z < H; ++z)
        for (int x = -H; x < H; ++x) {
            int i = at(x, z);
            auto& c = l.cells[i];
            float a = noise(float(x), float(z), 52, l.key + 51), b = noise(float(x), float(z), 16, l.key + 52), f = noise(float(x), float(z), 4, l.key + 53);
            float worn = c.bank > 0 ? c.wear * (.93f + .07f * f) : 0;
            float bed = 1 - smooth(.1f, 1.6f + .67f * f, c.brook);
            float shore = max(max(worn, bed), 1 - smooth(1, max(2.f, (6 + 3.3f * b + 1.4f * f + 6 * c.bar) * (.25f + 1.5f * l.look.beach)), c.bank));
            // (sand: up to where the beach ends, its upper edge frayed; on the bed off it too)
            const float sandy = l.sandy(x, z);
            shore = max(shore, smooth(.18f, .62f, sandy + .22f * f + .12f * b) * (sandy > 0));
            // (blown sand: grass holds it in tussocks, close together on the dunes, thicker inland; in a canyon a few dry ones)
            const float holds = l.tussock(x, z) + .25f * f;
            const float marram = l.sea ? smooth(.02f, .25f, c.drift) * mix(smooth(.12f, .5f, holds), smooth(-.35f, .25f, holds), smooth(28, 58, c.bank)) : .5f * smooth(.1f, .4f, c.drift) * smooth(.42f, .75f, holds);
            const float beachy = l.shoreSand(x, z), dune = beachy * smooth(5, 12, c.bank) * smooth(.95f, .35f, beachy + .25f * b) * (1 - smooth(0, .3f, c.drift));
            const float bare = shore > 0 ? max(sandy, .6f * l.sand * bed) * (1 - .55f * worn * smooth(2, 6, c.bank)) : 0;
            float rock = c.stone * (1 - shore);
            float cover = max(.87f * c.forest, shade[i]);
            float leaves = (1 - rock - shore) * cover;
            float grass = sat(1 - rock - shore - leaves);
            // (tussocks and low scrub: beyond the last grass drawn, a slope was smooth as felt)
            const float tuft = noise(float(x), float(z), 2.1f, l.key + 77), scrub = smooth(.3f, .65f, noise(float(x), float(z), 6.5f, l.key + 78) + .35f * tuft) * smooth(-.3f, .4f, noise(float(x), float(z), 47, l.key + 79));
            float light = 1 + .14f * a + .1f * b + .09f * f - .12f * shade[i] - .4f * bed + (1 - shore) * (.17f * tuft - .3f * scrub * grass);
            float wet = c.wet * (1 - worn);
            auto channel = [&](int j, float meadow, float wood, float cliff, float beach, float pale) {
                beach = mix(beach, pale * (1 + .05f * a - .16f * smooth(3, -2, c.bank)), bare);
                if (l.form == 4) beach *= j == 0 ? 1.03f : j == 2 ? .90f : 1.f;  // (worn off its own warm rock)
                meadow *= j == 0 ? l.look.meadow.x : j == 1 ? l.look.meadow.y : l.look.meadow.z;
                l.colour[3 * i + j] = uint8_t(light * (grass * meadow + leaves * wood + rock * cliff + shore * beach));
            };
            // How dry the meadow is there, -1 lush to 1 straw: broad, then ragged at its edges; on slopes and brows more
            const float parched = std::clamp(1.1f * a + .5f * b + .4f * f + .7f * smooth(.12f, .55f, c.slope) - .9f * wet - .35f + .8f * l.look.dry, -1.f, 1.f), straw = max(0.f, parched), lush = max(0.f, -parched);
            // (meadow: no brighter than the grass that stands on it, or it glows and turns the haze green)
            channel(0, 62 - 12 * wet + 13 * straw - 9 * lush, 47 + 5 * b, 96, 90 - 26 * wet + 13 * worn, 150);
            channel(1, 73 - 5 * wet + 2 * straw - 5 * lush, 41 + 2 * b, 92, 82 - 23 * wet - 2 * worn, 133);
            channel(2, 28 + 2 * wet + 5 * straw - 4 * lush, 26, 85, 71 - 18 * wet - 19 * worn, 104);
            l.weight[3 * i] = uint8_t(255 * grass);
            l.weight[3 * i + 1] = uint8_t(255 * rock);
            l.weight[3 * i + 2] = uint8_t(255 * leaves);
            auto mask = [&](int j, float v) { l.masks[j][i] = uint8_t(sat(v) * 255); };
            float clear = smooth(1.6f, 4, c.trail) * smooth(-1, 4, c.opening) * (1 - c.wear);
            float dry = c.rock > .25f ? 0 : smooth(1, 3, c.bank) * smooth(0, 1, c.brook);
            float field = grass * dry;
            float edge = 4 * cover * (1 - cover);
            // (the turf is closed: thinner only where it is trodden, under trees in patches of light)
            mask(Grass, dry * (1 - rock - shore) * (grass * (1.02f + .1f * f - .3f * straw) + .5f * leaves * smooth(.1f, .7f, b + .5f * f)) * (.75f + .25f * clear) * smooth(.8f, .15f, c.wear));
            mask(Sprigs, dry * (1 - rock) * (1 - .8f * shore) * (grass + .35f * leaves * smooth(-.2f, .6f, b + .5f * f)) * smooth(1.f, .2f, c.wear + .25f * f));
            mask(Tall, (l.sea ? .95f * dry * clear * marram : 0) + field * clear * (smooth(-.25f, .55f, b + .45f * f + wet * .48f + .5f * lush - .8f * straw) + .5f * edge));
            float reed = smooth(7 + 9 * l.look.reeds, 2, min(c.bank, c.brook * 2)) * smooth(-.29f, .58f, b + .56f * f);
            float thin = smooth(.31f, .84f, c.slope) * smooth(.58f, .2f, wet) * grass;
            // (dry grass comes in by the ground's own dryness, so what stands and what it stands on turn together)
            mask(Brush, dry * clear * ((l.sea ? 1.f : .75f) * marram + reed + .5f * thin + grass * (.25f + .75f * straw) * smooth(-.45f, .5f, f - b) + .3f * leaves * smooth(.1f, .7f, -f)));
            mask(Tufts, dry * clear * (.67f * reed + .6f * thin + grass * smooth(.18f, .8f, straw + .25f * f)) * smooth(-.6f, .4f, f - b) + dry * clear * (.75f * dune * smooth(.05f, .5f, b + .6f * f) + (l.sea ? .30f : .95f) * marram));  // (and on the beach's upper edge, in tussocks)
            mask(Herbs, dry * clear * (.8f * leaves + .4f * edge) * smooth(-.15f, .55f, b + f) + .25f * field * clear * lush + (l.sea ? .30f * dry * clear * smooth(.3f, .7f, c.drift) * smooth(.05f, .5f, -holds) * smooth(.1f, .5f, b) : 0));
            // (ferns in colonies, some of them a whole hollow)
            const float colony = noise(float(x), float(z), 21, l.key + 81);
            mask(Ferns, l.look.ferns * leaves * clear * dry * smooth(.02f, .4f, colony + .3f * f + .45f * wet));
            mask(Leaves, dry * leaves * (1 - rock - shore) * (.8f + .3f * f) * (.55f + .45f * clear));
            mask(Bushes, dry * clear * (.75f * edge * smooth(-.1f, .5f, b + .4f * colony) + .5f * leaves * smooth(.15f, .6f, -colony + .4f * f)));
            mask(Weeds, dry * clear * (.5f * edge + .3f * field * smooth(.1f, .7f, b - a) + .4f * leaves * smooth(.2f, .6f, f - colony)));
            mask(Blades, dry * (1 - rock - shore) * (grass * (1 - .65f * straw) * (.62f + .38f * smooth(-.5f, .2f, b + .5f * f)) + .3f * leaves * smooth(.1f, .7f, b + .5f * f)) * smooth(.65f, .1f, c.wear));
            // (cattails stand in still water no deeper than the knee and just out of it, in colonies)
            const float rushes = l.sea ? 0 : smooth(-3.6f, -1.6f, c.bank) * smooth(2.4f, .6f, c.bank) * smooth(.75f, .4f, c.water - c.y);
            mask(Cattails, rushes * (1 - rock) * smooth(2, 5, c.trail) * smooth(.05f, .4f, noise(float(x), float(z), 14, l.key + 83) + .25f * f + .75f * l.look.reeds - .3f));
            mask(Gravel, (1 - .86f * sandy) * dry * (clear * (max(shore - c.drift, 0.f) + .42f * rock) + worn * (.62f + .31f * b)) * (.8f + .2f * f));
            mask(Litter, clear * dry * leaves * smooth(-.5f, .5f, a + .6f * f));
        }
    flowers(l);
}
void populate(Land& l) {
    dress(l);
    ecology(l);
    Cliffs cliffs(l);
    cliffs.walls();
    cliffs.dress();
    cliffs.groups();
    for (auto& c : l.cells) {
        if (c.blocked || c.slope > .83f) c.forest = 0;
        else if (c.ledge) c.forest = max(c.forest, .72f);
        else if (c.bank > 8 && c.trail > 15) c.forest = max(c.forest, .31f * c.runoff);
    }
    Details details(l);
    details.path();
    details.banks();
    if (l.structures) {
        places(l);
        details.landmarks();
    } else
        details.wild();
    details.windfalls();
    place(l);
    rootMounds(l);
    for (auto& o : l.objects)
        if (o.kind == Shrub) --details.limit;
    details.scree(cliffs.faces);
    details.forestFloor();
    settle(l);
    paint(l);
}
}  // namespace land
