#include "field.h"

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <queue>
#include <utility>

namespace mapgen {
namespace {

constexpr int kAttempts = 8, kMinSolids = 10, kMaxSolids = 24;
constexpr int kMinRadius = 2250, kMaxRadius = 4500, kMaxHeight = 450;
constexpr int kBody = 50, kStartClearance = 100, kSpacing = 1150;
constexpr int kDuelMin = 1500, kDuelMax = 1700, kGrade = 25;
constexpr int kCoverReach = 150, kCoverHeight = 120;
constexpr int kCentreSpreadPct = 40, kCoverSpreadPct = 100;
constexpr int kLevelRim = 150;
constexpr int kInf = 10000000, kCount = kSide * kSide;
constexpr int kDirs[] = {1, -1, kSide, -kSide, kSide + 1, kSide - 1, 1 - kSide, -1 - kSide};

int sq(int n) { return n * n; }
bool between(int n, int lo, int hi) { return n >= lo && n <= hi; }
int xOf(int i) { return i % kSide - kHalf; }
int zOf(int i) { return i / kSide - kHalf; }
std::string where(int i) {
    return " at (" + std::to_string(xOf(i)) + ", " + std::to_string(zOf(i)) + ") m";
}

bool dimensions(const Solid& b) {
    switch (b.kind) {
        case Solid::kRock:
            return between(b.half_w, 100, 350) && between(b.half_d, 100, 350) && between(b.height, 220, 500);
        case Solid::kWall:
            return between(b.half_w, 150, 500) && between(b.half_d, 30, 60) && between(b.height, 200, 350);
        case Solid::kPlatform:
            return between(b.half_w, 100, 300) && between(b.half_d, 100, 300) && between(b.height, 100, 250);
        default: return false;
    }
}

// Fixed point so even checks of hand-adjusted boxes need no runtime trig.
constexpr int kUnit = 10000;
int sine(int degrees) {
    static constexpr int table[] = {
        0, 175, 349, 523, 698, 872, 1045, 1219, 1392, 1564, 1736, 1908, 2079,
        2250, 2419, 2588, 2756, 2924, 3090, 3256, 3420, 3584, 3746, 3907, 4067, 4226,
        4384, 4540, 4695, 4848, 5000, 5150, 5299, 5446, 5592, 5736, 5878, 6018, 6157,
        6293, 6428, 6561, 6691, 6820, 6947, 7071, 7193, 7314, 7431, 7547, 7660, 7771,
        7880, 7986, 8090, 8192, 8290, 8387, 8480, 8572, 8660, 8746, 8829, 8910, 8988,
        9063, 9135, 9205, 9272, 9336, 9397, 9455, 9511, 9563, 9613, 9659, 9703, 9744,
        9781, 9816, 9848, 9877, 9903, 9925, 9945, 9962, 9976, 9986, 9994, 9998, 10000,
    };
    int a = degrees % 180;
    return (degrees % 360 >= 180 ? -1 : 1) * table[std::min(a, 180 - a)];
}

struct Box {
    Solid b;
    int c, s;
    explicit Box(Solid solid) : b(solid), c(sine(b.yaw_deg + 90)), s(sine(b.yaw_deg)) {}

    // Squared distance to the footprint, in whole cm squared.
    int distance2(int x, int z) const {
        int dx = x - b.x, dz = z - b.z;
        int64_t u = std::max(0, std::abs(dx * c - dz * s) - b.half_w * kUnit);
        int64_t v = std::max(0, std::abs(dx * s + dz * c) - b.half_d * kUnit);
        return int((u * u + v * v) / sq(kUnit));
    }

    bool separates(const Box& other) const {
        int dx = other.b.x - b.x, dz = other.b.z - b.z;
        int angle = b.yaw_deg - other.b.yaw_deg + 360;
        int dc = std::abs(sine(angle + 90)), ds = std::abs(sine(angle));
        return std::abs(dx * c - dz * s) >= b.half_w * kUnit + other.b.half_w * dc + other.b.half_d * ds ||
               std::abs(dx * s + dz * c) >= b.half_d * kUnit + other.b.half_d * dc + other.b.half_w * ds;
    }
};

struct Grid {
    const Layout& l;
    std::vector<Box> boxes;
    std::vector<uint8_t> open, cover;

    explicit Grid(const Layout& layout) : l(layout), open(kCount), cover(kCount) {}

    // A flat foundation on the actual grid, including every triangle
    // beneath a fractional corner. Mark body clearance and cover sources
    // only in the box's neighbourhood.
    bool stamp(const Box& box) {
        const Solid& b = box.b;
        int reach = (b.half_w + b.half_d + kCoverReach + 199) / 100;
        bool supported = true;
        for (int z = b.z / 100 - reach; z <= b.z / 100 + reach; ++z) {
            for (int x = b.x / 100 - reach; x <= b.x / 100 + reach; ++x) {
                int i = at(x, z);
                int d = box.distance2(100 * x, 100 * z);
                if (d <= sq(kBody)) open[i] = 0;
                if (d <= sq(kCoverReach) && b.y + b.height >= l.height[i] + kCoverHeight)
                    cover[i] = 1;
                if (box.distance2(x * 100 + 50, z * 100 + 50) > sq(71)) continue;
                Box cell({Solid::kPlatform, x * 100 + 50, 0, z * 100 + 50, 0, 50, 50, 0});
                if (box.separates(cell) || cell.separates(box)) continue;
                for (int j : {i, i + 1, i + kSide, i + kSide + 1})
                    if (l.ground[j] == kOutside || l.height[j] != b.y) supported = false;
            }
        }
        return supported;
    }

    bool step(int i, int dir) const {
        int j = i + kDirs[dir];
        if (!open[j]) return false;
        if (dir < 4) return true;
        // Do not squeeze diagonally between two boxes or cut a ledge.
        int dx = (dir % 2 == 0) ? 1 : -1;
        return open[i + dx] && open[j - dx];
    }

    // Reverse multi-source Dijkstra doubles as a flood fill. Every edge
    // is reversible, only its cost changes (2 m per metre of ascent).
    std::vector<int> costs(int goal) const {
        using Entry = std::pair<int, int>;
        std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> queue;
        std::vector<int> cost(kCount, kInf);
        for (int i = 0; i < kCount; ++i) {
            if (open[i] && (goal < 0 ? cover[i] != 0 : i == goal)) {
                cost[i] = 0;
                queue.emplace(0, i);
            }
        }
        while (!queue.empty()) {
            auto [c, i] = queue.top();
            queue.pop();
            if (cost[i] != c) continue;
            for (int dir = 0; dir < 8; ++dir) {
                if (!step(i, dir)) continue;
                int j = i + kDirs[dir];
                int next = c + (dir < 4 ? 100 : 141) + 2 * std::max(0, l.height[i] - l.height[j]);
                if (next >= cost[j]) continue;
                cost[j] = next;
                queue.emplace(next, j);
            }
        }
        return cost;
    }

    // Sample at most half a metre apart along either grid axis.
    bool visible(const Start& a, const Start& b, int eye) const {
        int n = std::max(std::abs(a.x - b.x), std::abs(a.z - b.z)) / 50 + 1;
        for (int t = 1; t < n; ++t) {
            int x = a.x + (b.x - a.x) * t / n, z = a.z + (b.z - a.z) * t / n;
            int y = eye + a.y + (b.y - a.y) * t / n;
            int i = at((x + (x < 0 ? -50 : 50)) / 100, (z + (z < 0 ? -50 : 50)) / 100);
            if (l.height[i] >= y) return false;
            for (const Box& box : boxes)
                if (box.b.y + box.b.height >= y && box.distance2(x, z) == 0) return false;
        }
        return true;
    }
};

int spread(const std::vector<int>& costs, int weight, int tolerance) {
    int sum = 0, low = kInf, high = 0;
    for (int c : costs) {
        if (c == kInf) return weight;
        sum += c;
        low = std::min(low, c);
        high = std::max(high, c);
    }
    // Penalize the range relative to the mean. Saturate at tolerance %.
    int64_t penalty = int64_t(weight) * 100 * (high - low) * int(costs.size());
    return int(std::min<int64_t>(weight, penalty / std::max<int64_t>(1, int64_t(tolerance) * sum)));
}

int score(const Grid& f, const std::vector<int>& centre, int ends, int relief) {
    const Layout& l = f.l;
    auto cover = f.costs(-1);
    const Start* spots = l.settings.duel ? l.duel : l.starts.data();
    int count = l.settings.duel ? 2 : int(l.starts.size());
    std::vector<int> toCentre, toCover;
    int exposed = 0, rays = 0;
    for (int a = 0; a < count; ++a) {
        int i = at(spots[a].x / 100, spots[a].z / 100);
        toCentre.push_back(centre[i]);
        toCover.push_back(cover[i] == kInf ? kInf : cover[i] + kCoverReach);
        for (int b = 0; b < a; ++b) {
            for (int eye : {120, 180}) {
                exposed += f.visible(spots[a], spots[b], eye);
                ++rays;
            }
        }
    }
    return 100 - spread(toCentre, 30, kCentreSpreadPct) - spread(toCover, 20, kCoverSpreadPct)
               - 25 * exposed / rays - std::min(10, ends) - std::max(0, 15 - relief / 20);
}
}  // namespace

Report check_layout(const Layout& l) {
    if (l.field) return check_field(l);
    Report report;
    auto fail = [&](const std::string& why) { report.problems.push_back(why); };
    const Settings& s = l.settings;
    if (!between(s.fighters, 2, 8) || (s.sides != 0 && !between(s.sides, 2, 4)) ||
        !between(s.attempt, 0, kAttempts - 1)) fail("Fighter count, sides or attempt out of range");
    if (!between(l.radius, kMinRadius, kMaxRadius) || l.rim.size() != 72 ||
        l.height.size() != kCount || l.ground.size() != kCount) fail("Bad radius, rim or grid size");
    if (l.starts.size() < 8 || l.starts.size() > 12) fail("Expected 8 to 12 starts");
    if (l.solids.size() > kMaxSolids) fail("More than 24 solids");
    if (!report.problems.empty()) return report;
    if (l.solids.size() < kMinSolids) fail("Only " + std::to_string(l.solids.size()) + " solids, need 10");

    int inner = l.radius;
    for (int r : l.rim) {
        if (!between(r, l.radius - 200, l.radius)) {
            fail("Rim outside the allowed 2 m band");
            return report;
        }
        inner = std::min(inner, r);
    }
    Grid field(l);
    int low = kMaxHeight, high = 0;
    for (int i = 0; i < kCount; ++i) {
        int d2 = sq(xOf(i) * 100) + sq(zOf(i) * 100);
        if (l.ground[i] > kLedge || !between(l.height[i], 0, kMaxHeight)) {
            fail("Invalid ground type or height" + where(i));
            return report;
        }
        if (l.ground[i] == kOutside) {
            if (d2 < sq(inner)) {
                fail("Hole in the arena" + where(i));
                return report;
            }
            continue;
        }
        if (d2 > sq(l.radius)) {
            fail("Ground beyond the border" + where(i));
            return report;
        }
        low = std::min(low, l.height[i]);
        high = std::max(high, l.height[i]);
        field.open[i] = l.ground[i] != kLedge && d2 <= sq(inner - kBody);
    }
    // Check each possible triangle gradient before trusting the labels.
    // In particular, two legal 20% axes together can exceed a 25% grade.
    for (int z = -kHalf; z < kHalf; ++z) {
        for (int x = -kHalf; x < kHalf; ++x) {
            int a = at(x, z), b = a + 1, c = a + kSide, d = c + 1;
            auto diff = [&](int i, int j) { return std::abs(l.height[i] - l.height[j]); };
            int dx = std::max(diff(a, b), diff(c, d)), dz = std::max(diff(a, c), diff(b, d));
            if (!dx && !dz) continue;
            bool steep = sq(dx) + sq(dz) > sq(kGrade);
            for (int i : {a, b, c, d}) {
                if (l.ground[i] == kOutside) continue;
                if (l.ground[i] == kPad || (steep && l.ground[i] != kLedge)) {
                    fail((steep ? "Unmarked drop" : "Sloping pad") + where(i));
                    return report;
                }
                if (sq(xOf(i) * 100) + sq(zOf(i) * 100) > sq(inner - kLevelRim)) {
                    fail("Slope too near the border" + where(i));
                    return report;
                }
            }
        }
    }

    auto inBounds = [&](int x, int z, int y) {
        return between(x, -l.radius, l.radius) && between(z, -l.radius, l.radius) &&
               between(y, 0, kMaxHeight) && sq(x) + sq(z) < sq(inner);
    };
    for (const Solid& b : l.solids) {
        if (!dimensions(b) || !inBounds(b.x, b.z, b.y) || !between(b.yaw_deg, 0, 359)) {
            fail("Invalid solid " + std::to_string(field.boxes.size() + 1));
            return report;
        }
        Box box(b);
        std::string here = where(at(b.x / 100, b.z / 100));
        for (const Box& other : field.boxes) {
            if (!box.separates(other) && !other.separates(box)) fail("Overlapping solids" + here);
        }
        if (!field.stamp(box)) fail("Solid lacks level support" + here);
        field.boxes.push_back(box);
    }

    auto checkSpot = [&](Start p, const std::string& name) {
        if (!inBounds(p.x, p.z, p.y) || !between(p.yaw_deg, 0, 359)) {
            fail(name + " outside the arena or out of range");
            return false;
        }
        int i = at(p.x / 100, p.z / 100);
        if (!field.open[i]) fail(name + " cannot be stood on" + where(i));
        for (int dz = -1; dz <= 1; ++dz) {
            for (int dx = -1; dx <= 1; ++dx) {
                int j = i + dz * kSide + dx;
                if (l.ground[j] == kOutside || l.height[j] != p.y) {
                    fail(name + " off level ground" + where(i));
                    return false;
                }
            }
        }
        for (const Box& box : field.boxes) {
            if (box.distance2(p.x, p.z) <= sq(kStartClearance)) {
                fail(name + " within 1 m of a solid" + where(i));
                return false;
            }
        }
        return true;
    };
    if (!checkSpot({l.centre_x, l.centre_y, l.centre_z, 0}, "Centre")) return report;
    auto apart = [](Start a, Start b) { return sq(a.x - b.x) + sq(a.z - b.z); };
    for (int i = 0; i < int(l.starts.size()); ++i) {
        if (!checkSpot(l.starts[i], "Start " + std::to_string(i + 1))) return report;
        for (int j = 0; j < i; ++j) {
            if (apart(l.starts[i], l.starts[j]) < sq(kSpacing))
                fail("Starts " + std::to_string(j + 1) + " and " + std::to_string(i + 1) + " closer than 11.5 m");
        }
    }
    for (Start p : l.duel) if (!checkSpot(p, "Duel start")) return report;
    if (!between(apart(l.duel[0], l.duel[1]), sq(kDuelMin), sq(kDuelMax)) || l.duel[0].y != l.duel[1].y)
        fail("Duel starts must be level and 15 to 17 m apart");

    auto centre = field.costs(at(l.centre_x / 100, l.centre_z / 100));
    int ends = 0, unreachable = 0, first = -1;
    for (int i = 0; i < kCount; ++i) {
        if (!field.open[i]) continue;
        if (centre[i] == kInf) {
            if (!unreachable++) first = i;
            continue;
        }
        int exits = 0;
        for (int dir = 0; dir < 4; ++dir) exits += field.step(i, dir);
        if (exits < 2) ++ends;
    }
    if (unreachable)
        fail(std::to_string(unreachable) + " ground points cut off from centre, first" + where(first));

    // A one-cell pit might consist entirely of ledge samples. Require an
    // escape along grade-limited edges from these samples too, without
    // letting such edges join otherwise separated walkable regions.
    std::vector<int> fringe;
    std::vector<uint8_t> escaped = field.open;
    for (int i = 0; i < kCount; ++i) {
        if (l.ground[i] != kLedge) continue;
        for (int dir = 0; dir < 4; ++dir) {
            int j = i + kDirs[dir];
            if (escaped[j] && std::abs(l.height[i] - l.height[j]) <= kGrade) {
                fringe.push_back(i);
                escaped[i] = 1;
                break;
            }
        }
    }
    for (size_t k = 0; k < fringe.size(); ++k) {
        int i = fringe[k];
        for (int dir = 0; dir < 4; ++dir) {
            int j = i + kDirs[dir];
            if (!escaped[j] && l.ground[j] == kLedge && std::abs(l.height[i] - l.height[j]) <= kGrade) {
                escaped[j] = 1;
                fringe.push_back(j);
            }
        }
    }
    for (int i = 0; i < kCount; ++i) {
        if (!escaped[i] && l.ground[i] == kLedge) {
            fail("Trapped on a ledge or in a pit" + where(i));
            break;
        }
    }
    report.score = score(field, centre, ends, high - low);
    report.ok = report.problems.empty();
    return report;
}

Layout make_checked(Settings s, Report* report) {
    Layout best;
    Report result;
    for (s.attempt = 0; s.attempt < kAttempts; ++s.attempt) {
        Layout l = make_layout(s);
        Report r = check_layout(l);
        if (r.ok || !s.attempt || r.score > result.score) {
            best = std::move(l);
            result = std::move(r);
        }
        if (result.ok) break;
    }
    if (report) *report = std::move(result);
    return best;
}

}  // namespace mapgen
