#include "field.h"

#include <algorithm>
#include <cstdlib>

namespace mapgen {
namespace {

// Plan in metres. Only the finished heights, starts and boxes are in cm.
constexpr int kRise = 150, kRun = 7, kMaxGrade = 25;
constexpr int kSpawnClearance = 300, kRimClearance = 350, kBoxGap = 300;
constexpr int kGateCount = 8;

struct Point {
    int x, z;
};

int sq(int n) { return n * n; }
Point turn(Point p, int quarters) {
    while (quarters-- > 0) p = {p.z, -p.x};
    return p;
}

enum Shape { Court, Bowl, Twins, Steps, Ruins, ShapeCount };
const char* const names[] = {"court", "bowl", "twins", "steps", "ruins"};

enum Role { Centre, Gate, Junction, Duel };
struct Node {
    Point p;
    Role role;
};
struct Lane {
    int from, to, halfWidth;
};
struct Terrace {
    int x, z0, z1, cut;  // [-x,x] with clipped corners
    bool contains(Point p) const {
        int inset = std::min(p.z - z0, z1 - p.z);
        return inset >= 0 && std::abs(p.x) <= x - std::max(0, cut - inset);
    }
};
struct Ramp {
    int terrace, lip, toe, halfWidth;
};

struct Plan {
    std::vector<Node> nodes;
    std::vector<Lane> lanes;
    std::vector<Terrace> shelves;
    std::vector<Ramp> ramps;
    int gates[kGateCount];
    int base = 0, sign = 1;

    int node(Point p, Role role) {
        nodes.push_back({p, role});
        return int(nodes.size()) - 1;
    }

    // Either carve down from rim level or build up from the floor. Each
    // ramp belongs to just one layer, including on the three-tier ridge.
    void ramp(Point p, int dx, int dz, int halfWidth, int run = kRun) {
        int lip = node(p, Junction);
        int toe = node({p.x + dx * run, p.z + dz * run}, Junction);
        ramps.push_back({int(shelves.size()) - 1, lip, toe, halfWidth});
        lanes.push_back({lip, toe, halfWidth});
    }

    int height(Point p) const {
        int y = base;
        for (int i = 0; i < int(shelves.size()); ++i) {
            if (shelves[i].contains(p)) {
                y += sign * kRise;
                continue;
            }
            for (const Ramp& r : ramps) {
                if (r.terrace != i) continue;
                Point a = nodes[r.lip].p, b = nodes[r.toe].p;
                int run = std::abs(b.x - a.x) + std::abs(b.z - a.z);
                int along = ((p.x - a.x) * (b.x - a.x) + (p.z - a.z) * (b.z - a.z)) / run;
                int across = a.x == b.x ? p.x - a.x : p.z - a.z;
                if (along > 0 && along < run && std::abs(across) <= r.halfWidth)
                    y += sign * ((kRise * (run - along) + run / 2) / run);
            }
        }
        return y;
    }
};

Plan graph(Shape shape, int radius, const Settings& s) {
    Random paths(s, kStreamPaths), heights(s, kStreamHeights), starts(s, kStreamStarts);
    Plan g;
    int centre = g.node({0, 0}, Centre);
    for (int side : {-1, 1}) {
        int end = g.node({8 * side, 0}, Duel);
        g.lanes.push_back({centre, end, 3});
    }

    // Opposite anchors balance exactly: the script averages the markers
    // for item placement. The smallest octagon still has a 13 m chord.
    int belt = std::max(18, (radius * 72 + 50) / 100 + starts.range(0, 1));
    int diag = (belt * 71 + 50) / 100;
    for (int i = 0; i < kGateCount; ++i) {
        Point p = (i % 2) ? Point{diag, diag} : Point{0, belt};
        g.gates[i] = g.node(turn(p, i / 2), Gate);
    }
    for (int i = 0; i < kGateCount; ++i)
        g.lanes.push_back({g.gates[i], g.gates[(i + 1) % kGateCount], 2});

    if (shape == Court || shape == Bowl) {
        // The bowl has a broad continuous high walk. In the court the
        // short way through is on top and the protected rotation is below.
        int layers = radius >= 39 && heights.chance(60) ? 2 : 1;
        if (shape == Bowl) {
            g.base = layers * kRise;
            g.sign = -1;
        }
        int x = layers == 2 ? 10 : heights.range(10, std::clamp(belt - 10, 10, 14));
        int z = layers == 2 ? heights.range(5, 8) : heights.range(5, std::min(diag - 4, 12));
        int run = layers == 2 ? 6 : kRun;
        bool paired = shape == Bowl || radius < 28 || paths.chance(40);
        int offset = paths.range(-2, 2);
        for (int i = 0; i < layers; ++i) {
            int w = x + i * 10, d = z + i * 10;
            // Never clip away the top of a ramp at a bevel.
            int cut = std::min({d - 3, w - 8, shape == Bowl ? 5 : 2});
            g.shelves.push_back({w, -d, d, cut});
            for (int side : {-1, 1}) {
                if (paired) {
                    for (int lane : {-5, 5}) g.ramp({lane, side * d}, 0, side, 3, run);
                } else {
                    g.ramp({side * offset, side * d}, 0, side, 4, run);
                }
                if (radius >= 28) g.ramp({side * w, 0}, side, 0, 3, run);
            }
        }
    } else if (shape == Twins) {
        // Two independent summits. Stay in the low saddle to rush the
        // sword, or take a long traverse from either flank for height.
        for (int side : {-1, 1}) {
            int layers = radius >= 36 && heights.chance(65) ? 2 : 1;
            int near = heights.range(6, 7);
            int far = std::max(near + 6, std::min(diag - 3, near + heights.range(7, 11)));
            int mid = (near + far) / 2;
            for (int i = layers - 1; i >= 0; --i) {
                int w = 4 + i * 10 + (radius - 23) / 6;
                g.shelves.push_back({w, side > 0 ? near : -far, side > 0 ? far : -near, 0});
                for (int dx : {-1, 1}) g.ramp({dx * w, side * mid}, dx, 0, 3);
            }
        }
    } else if (shape == Steps) {
        // A long asymmetric ascent. Turn ninety degrees on the middle
        // landing to reach the upper shelves.
        int far = diag - 3;
        int layers = radius >= 38 && heights.chance(60) ? 3 : 2;
        int width = layers == 3 ? 24 : std::min(18, 13 + (radius - 23) / 2);
        g.shelves.push_back({width, -5, far, 1});
        for (int x : {-6, 6}) g.ramp({x, -5}, 0, -1, 3);
        // Shift the side entrances towards the back when they would
        // otherwise run right through a start on the east or west.
        int entry = belt >= width + 10 ? 0 : std::max(6, far - 5);
        for (int side : {-1, 1}) g.ramp({side * width, entry}, side, 0, 3, 6);
        for (int i = layers - 2; i >= 0; --i) {
            int w = 4 + i * 10;
            int bottom = std::min(5, far - 6);
            g.shelves.push_back({w, bottom, far, 0});
            for (int dx : {-1, 1}) g.ramp({dx * w, (bottom + far) / 2}, dx, 0, 3, 6);
        }
    } else {
        // The broken walls leave two cross streets and a bypass on each side.
        for (int side : {-1, 1}) {
            int a = g.node({-8, 7 * side}, Junction);
            int b = g.node({8, 7 * side}, Junction);
            g.lanes.push_back({a, b, 2});
            g.lanes.push_back({a, g.gates[side > 0 ? 7 : 5], 2});
            g.lanes.push_back({b, g.gates[side > 0 ? 1 : 3], 2});
        }
    }

    // Join each outer gate to its nearest ramp landing, or run an aisle
    // straight to the court on level ground. Link the inner ends to the court.
    for (int gate : g.gates) {
        int best = centre, distance = 10000;
        Point p = g.nodes[gate].p;
        for (const Ramp& r : g.ramps) {
            Point q = g.nodes[r.toe].p;
            int d = sq(p.x - q.x) + sq(p.z - q.z);
            if (d < distance && g.height(q) == g.height(p)) {
                best = r.toe;
                distance = d;
            }
        }
        g.lanes.push_back({gate, best, 2});
    }
    for (const Ramp& r : g.ramps) {
        if (g.height(g.nodes[r.lip].p) == g.height({0, 0}))
            g.lanes.push_back({r.lip, centre, 2});
    }
    return g;
}

void raster(Layout& l, const Plan& g) {
    l.height.resize(kSide * kSide);
    l.ground.resize(kSide * kSide);
    for (int z = -kHalf; z <= kHalf; ++z) {
        for (int x = -kHalf; x <= kHalf; ++x) {
            int i = at(x, z);
            l.height[i] = g.height({x, z});
            if (sq(x * 100) + sq(z * 100) > sq(l.radius)) continue;
            l.ground[i] = kOpen;
            for (const Lane& lane : g.lanes) {
                Point a = g.nodes[lane.from].p, b = g.nodes[lane.to].p;
                int dx = b.x - a.x, dz = b.z - a.z;
                int dot = (x - a.x) * dx + (z - a.z) * dz;
                int len2 = sq(dx) + sq(dz);
                if (dot >= 0 && dot <= len2 && len2 &&
                    sq((x - a.x) * dz - (z - a.z) * dx) <= sq(lane.halfWidth) * len2) {
                    l.ground[i] = kPath;
                    break;
                }
            }
            for (const Node& n : g.nodes) {
                if (n.role != Junction && sq(n.p.x - x) + sq(n.p.z - z) <= (n.role == Centre ? 9 : 4))
                    l.ground[i] = kPad;
            }
        }
    }
    // Mark BOTH shoulders of a drop. Test either diagonal of the terrain
    // quad, so a ramp's transverse edge cannot become a walkable shortcut.
    for (int z = -kHalf; z < kHalf; ++z) {
        for (int x = -kHalf; x < kHalf; ++x) {
            int a = at(x, z), b = a + 1, c = a + kSide, d = c + 1;
            auto delta = [&](int i, int j) { return std::abs(l.height[i] - l.height[j]); };
            int dx = std::max(delta(a, b), delta(c, d));
            int dz = std::max(delta(a, c), delta(b, d));
            if (!dx && !dz) continue;
            bool steep = sq(dx) + sq(dz) > sq(kMaxGrade);
            for (int i : {a, b, c, d}) {
                if (l.ground[i] != kOutside && l.ground[i] != kLedge)
                    l.ground[i] = steep ? kLedge : kRamp;
            }
        }
    }
}

int extentX(const Solid& b) { return b.yaw_deg == 0 ? b.half_w : b.half_d; }
int extentZ(const Solid& b) { return b.yaw_deg == 0 ? b.half_d : b.half_w; }

// Only use level foundations, including under the corners of a thin wall.
// Keep clear of both ramp mouths and the entire last stretch before the rim.
bool place(Layout& l, const Plan& g, Solid b) {
    int w = extentX(b), d = extentZ(b);
    if (sq(std::abs(b.x) + w) + sq(std::abs(b.z) + d) > sq(l.radius - kRimClearance)) return false;
    for (const Node& n : g.nodes) {
        int dx = std::max(0, std::abs(b.x - n.p.x * 100) - w);
        int dz = std::max(0, std::abs(b.z - n.p.z * 100) - d);
        int clearance = n.role == Centre || n.role == Junction ? 200 : kSpawnClearance;
        if (sq(dx) + sq(dz) < sq(clearance)) return false;
    }
    for (const Solid& a : l.solids) {
        int dx = std::max(0, std::abs(b.x - a.x) - w - extentX(a));
        int dz = std::max(0, std::abs(b.z - a.z) - d - extentZ(a));
        if (sq(dx) + sq(dz) < sq(kBoxGap)) return false;
    }
    b.y = l.height[at(b.x / 100, b.z / 100)];
    for (int z = b.z / 100 - (d + 99) / 100; z <= b.z / 100 + (d + 99) / 100; ++z) {
        for (int x = b.x / 100 - (w + 99) / 100; x <= b.x / 100 + (w + 99) / 100; ++x) {
            int i = at(x, z);
            if (l.height[i] != b.y || l.ground[i] == kLedge || l.ground[i] == kRamp) return false;
        }
    }
    l.solids.push_back(b);
    return true;
}

void cover(Layout& l, const Plan& g, Shape shape) {
    Random rng(l.settings, kStreamCover);
    // Paired rocks or staggered walls break the 16 m duel charge, with
    // room to pass between them for the sword.
    int flank = rng.chance(50) ? 1 : -1;
    int length = rng.range(150, 210);
    bool rocks = shape != Ruins && rng.chance(50);
    for (int side : {-1, 1}) {
        Solid b = rocks ? Solid{Solid::kRock, 300 * side, 0, 0, 0, 100, length - 50, 290}
                        : Solid{Solid::kWall, 300 * side, 0, 100 * side * flank, 90, length, 45, 250};
        if (!place(l, g, b))
            place(l, g, {Solid::kWall, 300 * side, 0, 0, 90, 150, 45, 250});
    }

    int radius = l.radius / 100;
    int target = std::min(24, radius / 2 + rng.range(1, 4));
    auto candidate = [&](int x, int z, bool hard) {
        int yaw = rng.chance(50) ? 90 : 0;
        Solid b{};
        if (rng.chance(shape == Ruins ? 68 : 32)) {
            b = {Solid::kWall, x, 0, z, yaw, rng.range(150, shape == Ruins ? 440 : 320),
                 rng.range(30, 60), rng.range(200, 350)};
        } else if (!hard && rng.chance(42)) {
            b = {Solid::kPlatform, x, 0, z, yaw, rng.range(100, 265), rng.range(100, 225), rng.range(100, 210)};
        } else {
            b = {Solid::kRock, x, 0, z, yaw, rng.range(100, 225), rng.range(100, 210), rng.range(220, 460)};
        }
        return place(l, g, b);
    };

    int first = rng.range(0, 7);
    for (int j = 0; j < kGateCount; ++j) {
        Point p = g.nodes[g.gates[(first + j) % kGateCount]].p;
        // Try the direct charge first, then fan out along the arc if a
        // ramp needs the space. Never put a box behind the anchor.
        for (int t = 0; t < 36; ++t) {
            int in = rng.range(5, 6), across = rng.range(-1, 1);
            if (t >= 8) {
                in = rng.range(1, 5);
                across = rng.range(4, 7) * (rng.chance(50) ? 1 : -1);
            }
            int r = g.nodes[g.gates[0]].p.z;
            if (candidate(100 * (p.x - (p.x * in - p.z * across) / r),
                          100 * (p.z - (p.z * in + p.x * across) / r), true)) break;
        }
    }
    // A second line of cover between the outer gates and the court.
    for (int j = 0; j < 8 && radius >= 28 && int(l.solids.size()) < target - 4; ++j) {
        int i = (first + j) % 8;
        Point p = g.nodes[g.gates[i]].p, q = g.nodes[g.gates[(i + 1) % 8]].p;
        for (int t = 0; t < 8; ++t) {
            int x = (p.x + q.x) / 4 + rng.range(-3, 3);
            int z = (p.z + q.z) / 4 + rng.range(-3, 3);
            if (l.ground[at(x, z)] == kOpen && candidate(x * 100, z * 100, false)) break;
        }
    }
    // Interrupt throws between neighbours, then fill the remaining spaces
    // between routes. Bound even a futile search on a tight ladder map.
    for (int j = 0; j < 8 && int(l.solids.size()) < target; ++j) {
        int i = (first + j) % 8;
        Point p = g.nodes[g.gates[i]].p, q = g.nodes[g.gates[(i + 1) % 8]].p;
        for (int t = 0; t < 5; ++t) {
            int x = (p.x + q.x) / 2 + rng.range(-1, 1);
            int z = (p.z + q.z) / 2 + rng.range(-1, 1);
            if (candidate(x * 100, z * 100, true)) break;
        }
    }
    for (int t = 0; t < 500 && int(l.solids.size()) < target; ++t) {
        int x = rng.range(-radius, radius), z = rng.range(-radius, radius);
        if (l.ground[at(x, z)] == kOpen) candidate(x * 100, z * 100, false);
    }
    // Tight maps can have very little unreserved turf. Try short
    // barricades on the circuit with room to go round either end.
    for (int t = 0; t < 800 && l.solids.size() < 10; ++t) {
        int x = rng.range(-radius, radius), z = rng.range(-radius, radius);
        place(l, g, {Solid::kWall, x * 100, 0, z * 100, rng.chance(50) ? 90 : 0, 150, 35, 230});
    }
}

void rotate(Layout& l, int quarters) {
    if (!quarters) return;
    auto height = l.height;
    auto ground = l.ground;
    for (int z = -kHalf; z <= kHalf; ++z) {
        for (int x = -kHalf; x <= kHalf; ++x) {
            Point q = turn({x, z}, quarters);
            l.height[at(q.x, q.z)] = height[at(x, z)];
            l.ground[at(q.x, q.z)] = ground[at(x, z)];
        }
    }
    auto spin = [&](auto& item) {
        Point q = turn({item.x, item.z}, quarters);
        item.x = q.x;
        item.z = q.z;
        item.yaw_deg = (item.yaw_deg + 90 * quarters) % 360;
    };
    for (Solid& b : l.solids) spin(b);
    for (Start& a : l.starts) spin(a);
    for (Start& a : l.duel) spin(a);
}
}  // namespace

Layout make_layout(const Settings& s) {
    if (s.theme == Settings::kField) return make_field(s);
    Layout l;
    l.settings = s;
    Random rng(s, kStreamShape);
    Shape shape = Shape(rng.range(0, ShapeCount - 1));
    l.shape = names[shape];
    int radius = s.duel ? rng.range(23, 26) : std::clamp(24 + 2 * std::clamp(s.fighters, 2, 8) + rng.range(-2, 2), 28, 45);
    l.radius = 100 * radius;
    // Constant radius, with the last few metres level all the way out.
    // No dependence on the angle convention used by the wall builder.
    l.rim.assign(72, l.radius);
    Plan g = graph(shape, radius, s);
    raster(l, g);
    cover(l, g, shape);
    l.centre_y = l.height[at(0, 0)];
    for (int i = 0; i < kGateCount; ++i) {
        Point p = g.nodes[g.gates[i]].p;
        l.starts.push_back({p.x * 100, l.height[at(p.x, p.z)], p.z * 100, (180 + i * 45) % 360});
    }
    for (int i = 0; i < 2; ++i) {
        int x = i ? 8 : -8;
        l.duel[i] = {x * 100, l.height[at(x, 0)], 0, i ? 270 : 90};
    }
    rotate(l, rng.range(0, 3));
    return l;
}

}  // namespace mapgen
