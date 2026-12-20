#include "land.h"
#include <stdexcept>

namespace land {
const char* const forms[] = {"River valley", "Lake basin",   "Rolling woods", "Lone mountain", "Dry canyons",
                             "Long ridge",   "Joined bowls", "Fen",           "Coast"};
const int Forms = int(sizeof forms / sizeof *forms);
namespace {
constexpr float pi = 3.14159265f;
struct Frame {
    float c, s;
    Point point(float u, float y, float v) const { return {c * u - s * v, y, s * u + c * v}; }
};

// Station the survey by distance, including the closing arc of a loop.
template <class Curve>
void walk(Land& l, const Frame& frame, Curve curve, bool loop = false) {
    auto& route = l.route;
    route.loop = loop;
    Point a = curve(0);
    route.path.push_back(frame.point(a.x, a.y, a.z));
    float d = 0;
    for (int j = 1; j <= 4096; ++j) {
        auto p = curve(j / 4096.f);
        float h = len(p.x - a.x, p.z - a.z);
        while (d + h >= 1) {
            float t = (1 - d) / h;
            route.path.push_back(frame.point(mix(a.x, p.x, t), mix(a.y, p.y, t), mix(a.z, p.z, t)));
            d -= 1;
        }
        d += h;
        a = p;
    }
    if (loop && d < .7f) route.path.pop_back();
    if (loop && d > .5f && d < .7f) {
        auto& p = route.path.back();
        auto q = route.path.front();
        p.x = mix(p.x, q.x, .2f);
        p.z = mix(p.z, q.z, .2f);
    }
}
float hump(float a) { return max(0.f, 1 - sq(a)); }
struct Shape {
    Land& l;
    Random& rng;
    unsigned k;
    Frame frame;
    float a, b, c, d, phase;
    // How far a path strays, `at` metres along it: feet don't keep a distance
    float stray(float at, float size, unsigned salt) const { return noise(at, 31, size, k + salt); }
    Shape(Land& land, Random& r) : l(land), rng(r), k(l.key) {
        float turn = roll(r, 0, 2 * pi);
        frame = {steady::cos(turn), steady::sin(turn)};
        phase = roll(r, 0, 2 * pi);
        a = roll(r);
        b = roll(r);
        c = roll(r);
        d = roll(r);
        l.dip = roll(r, .021f, .065f) * (r.chance(50) ? 1 : -1);
    }
    template <class Function>
    void field(Function sample) {
        for (int z = 511; z >= -512; --z)
            for (int x = -512; x < 512; ++x) {
                auto& p = l.cells[at(x, z)];
                float u = x * frame.c + z * frame.s, v = z * frame.c - x * frame.s;
                float warp = noise(u, v, 144, k + 11), fold = noise(u, v, 64, k + 12), grain = noise(u, v, 26, k + 16);
                sample(p, u, v, warp, fold, grain);
            }
    }
    void valley() {
        l.open = .38f + .35f * d;
        float basin = 102 + 157 * a, swing = 36 + 44 * b, reach = 55 + 33 * c, grade = .007f + .011f * d;
        auto centre = [&](float v) {
            return smooth(8, 118, std::abs(v)) * swing * (steady::sin(v / reach + phase) + .17f * steady::sin(v / 32 + phase));
        };
        walk(l, frame, [&](float t) {
            float u = 646 * t - 323, m = smooth(26, 144, std::abs(u));
            return Point{u, 1.32f + max(0.f, std::abs(u) - 31) * (.106f + .035f * d),
                         m * (52 * steady::sin(u / 83 + phase) + 19 * steady::sin(u / 39))};
        });
        field([&](Cell& p, float u, float v, float w, float f, float g) {
            float x = centre(v), off = u - x, t = std::abs(v);
            float width = 5 + 4 * d + smooth(16, 70, t) * (2.5f * f + 1.1f * g);
            p.bank = len(off, max(0.f, t - 360)) - width;
            p.low = p.water = v * grade;
            float bend = .5f * (centre(v - 42) + centre(v + 42)) - x;
            p.bar = std::clamp((off > 0 ? bend : -bend) / 13, -1.f, 1.f);
            float inland = mix(std::abs(off), std::abs(u - .22f * x), smooth(34, 210, std::abs(off)));
            float hollow = smooth(.62f, 0, std::abs(noise(u, v + 42 * w, 108, k + 14) + .21f * f));
            float rise = smooth(12 + 38 * a, basin + 65, inland + 40 * w + 9 * f);
            float heel = smooth(8, 65, p.bank);
            float hill = rise * (104 - 30 * a + 34 * w + 13 * f - 31 * hollow);
            float cliff = smooth(16, 36, p.bank + 5 * f) * smooth(111, 53, p.bank) * smooth(-.08f, -.9f, p.bar);
            float prow = max(
                0.f, 147 - 46 * a - .51f * len(u - 245, v + 174) - min(32.f, std::abs(v + 174 + .46f * (u - 245) + 17 * f)) - 15 * hollow);
            p.y = p.low + 1.32f + max(prow, hill + heel * (7 + 4 * w + 3 * f + 1.4f * g) + (31 - 9 * a) * cliff);
        });
    }
    void lake() {
        l.open = .33f + .32f * a;
        // Long, with a headland and two or three bays
        float rx = 76 + 25 * a, rz = rx * (1.42f + .38f * b), prom = .3f + .17f * c;
        float cape = pi + roll(rng, -.22f, .22f), bay[3], depth[3];
        for (int i = 0; i < 3; ++i) {
            bay[i] = (i == 0 ? 1.05f : i == 1 ? 2.2f : 4.3f) + roll(rng, -.2f, .2f);
            depth[i] = i == 1 && d < .4f ? 0 : roll(rng, .2f, .4f);
        }
        auto radius = [&](float t) {
            float q = 1 + .08f * steady::sin(3 * t + phase) + .05f * steady::cos(5 * t - 2 * phase) - prom * sq(hump((t - cape) / .34f));
            for (int i = 0; i < 3; ++i) q += depth[i] * sq(hump((t - bay[i]) / .36f));
            return q;
        };
        walk(l, frame, [&](float t) {
            float q = .69f + (2 * pi - 1.38f) * t;
            // (down to the water and away from it; across the necks of the bays and the headland, not round every one)
            float shore = 0;
            for (int i = -8; i <= 8; ++i) shore += steady::pow(radius(q + i * .035f), 12.f) / 17;
            shore = steady::pow(shore, 1 / 12.f);
            float away = 56 + 34 * stray(900 * t, 105, 71) + 5 * stray(900 * t, 40, 72);
            return Point{(rx * shore + away) * steady::cos(q), 3.4f + 4 * sq(1 - t) + 1.2f * steady::sin(3 * q + phase), (rz * shore + away) * steady::sin(q)};
        });
        field([&](Cell& p, float u, float v, float w, float f, float g) {
            float t = steady::atan2(v / rz, u / rx);
            if (t < 0) t += 2 * pi;
            p.water = 0;
            p.bank = (len(u / rx, v / rz) - radius(t)) * rx * 1.15f + 8 * f + 4 * g;
            float rock = 19 + 9 * d - len(u + rx * .24f + 4 * g, (v - rz * .33f) * 1.27f);
            if (c > .34f) rock = max(rock, 13 + 9 * b - len((u - rx * .32f) * 1.37f, v + rz * .31f + 3 * g));
            p.bank = max(p.bank, rock);
            p.bar = std::clamp(-steady::cos(3 * t + phase) + .6f * f, -1.f, 1.f);
            float back = smooth(rx + 18, rx + 176, u + 31 * w + 19 * f) * smooth(368, 81, std::abs(v + 72 * c));
            float hills = 2.2f * smooth(3, 40, p.bank) + (14 + 10 * w + 6 * f + 2 * g) * smooth(48, 170, p.bank);  // (low to the water: the lake is seen from the path)
            p.y = 2 + hills + back * (65 + 25 * d + 19 * w + 11 * f - 8 * smooth(.47f, 0, std::abs(f))) + max(0.f, rock * .41f);
        });
    }
    void woods() {
        l.open = .17f + .26f * a;
        float height = 24 + 17 * b, scale = 66 + 52 * c;
        walk(
            l, frame,
            [&](float t) {
                float q = 2 * pi * t;
                // (the stray on a circle, so it closes)
                float x = steady::cos(q), z = steady::sin(q);
                float off = 1 + .42f * noise(170 * x, 170 * z, 112, k + 73) + .09f * noise(170 * x, 170 * z, 52, k + 74);
                return Point{(168 + 22 * a) * off * x, -1, (112 + 46 * d) * off * z};
            },
            true);
        field([&](Cell& p, float u, float v, float w, float f, float g) {
            float roll = noise(u + 28 * w, v * .83f + 22 * f, scale, k + 33);
            float hill = .55f + .27f * roll + .19f * w + .097f * f;
            p.y = 2 + height * hill + 1.1f * g + 3.3f * steady::sin((v + 31 * w) / 56);
        });
    }
    void mountain() {
        l.open = .43f + .23f * d;
        float x0 = -54 - 26 * c, z0 = 25 + 29 * a, height = 113 + 42 * a, span = 207 + 50 * b;
        float spin = 3.55f + .74f * d;
        walk(l, frame, [&](float t) {
            float radius = 262 - 157 * t + 40 * stray(700 * t, 125, 75) * smooth(0, .12f, t) * smooth(1, .85f, t) + 4 * stray(700 * t, 46, 76);
            float angle = -1.14f + spin * (t + .028f * stray(700 * t, 160, 77) * smooth(0, .1f, t) * smooth(1, .9f, t));
            return Point{x0 + radius * steady::cos(angle), 9 + (58 + 19 * b) * t, z0 + radius * .81f * steady::sin(angle)};
        });
        field([&](Cell& p, float u, float v, float w, float f, float g) {
            float x = u - x0, z = (v - z0) * 1.11f;
            float r = len(x, z), q = steady::atan2(z, x);
            float fan = steady::sin((5 + int(3 * c)) * q + phase + w) + .5f * steady::sin(11 * q + 3 * f);
            float ribs = (22 * fan + 29 * w + 16 * f + 5 * g) * smooth(0, 105, r);
            float mass = height * steady::pow(sat(1 - (r + ribs) / span), 1.16f);
            float crag = 16 * smooth(145, 115, r + 19 * f) * smooth(39, 89, r) * smooth(-.75f, .3f, fan);
            float saddle = height * .64f - .49f * len(x + 115, z - 72) - 11 * std::abs(f);
            float toe = height * .43f - .36f * len(x - 149, z + 29 + 42 * w);
            // The long shoulder on the side the path leaves alone: a bent ridge down from the top, a dip, a second top
            float s = -.57f * x - .82f * z, across = .82f * x - .57f * z + 27 * steady::sin(s / 61 + phase) + 9 * f;
            float spine = height * (.87f + .05f * g) - .37f * s - 26 * sq(hump((s - 92) / 48)) + 15 * sq(hump((s - 158) / 52)) - (.92f + .3f * a) * std::abs(across);
            spine = s > 0 ? spine : 0;
            float plain = 9 + 6 * w + 4 * f + 1.6f * g;
            p.y = max({mass + crag, saddle, toe, plain, spine});
        });
    }
    void canyons() {
        l.open = .61f + .23f * a;
        float height = 37 + 12 * c;
        auto bend = [&](float u) { return (34 + 19 * d) * steady::sin(u / 78 + phase) + 16 * steady::sin(u / 39 - phase); };
        auto floor = [](float u) { return 8 + .009f * u; };
        walk(l, frame, [&](float t) {
            float u = 620 * t - 310;
            float offset = 79 * (smooth(-95, -267, u) - smooth(85, 263, u));
            return Point{u, floor(u) + height * smooth(79, 284, std::abs(u)), bend(u) + offset};
        });
        field([&](Cell& p, float u, float v, float w, float f, float g) {
            float y = v - bend(u);
            float width = 9 + 8 * b + 5 * f;
            float dist = std::abs(y) - width;
            float fork = 1e4f;
            for (float sign : {-1.f, 1.f}) {
                float t = y * sign;
                float arm = u + sign * (102 + 43 * a) - t * .5f + 33 * w + 13 * f;
                fork = min(fork, len(arm, max(0.f, -t)) - 11 - 5 * b);
                float branch = arm + .94f * (t - 147) + 24 * f;
                fork = min(fork, len(branch, max(0.f, 115 - t)) - 8);
            }
            float bank = min(dist, fork);
            float extent = smooth(415, 284, std::abs(u));
            float top = height + 6 * w + 4 * f + 2 * g;
            float rise = height * .48f * smooth(0, 18, bank) + height * .52f * smooth(24, 45, bank + 6 * f);
            float channel = rise + smooth(35, 61, bank) * (top - height);
            float mesa = len((u - 151) * .81f, v - 158 + 13 * w);
            float stack = len((u - 58 + 9 * f) * .82f, v - 179 + 12 * g);
            float table = 18 * smooth(74, 55, mesa + 4 * f) + 11 * smooth(48, 35, mesa);
            float flats = max(channel, top * (1 - extent));
            float spur = smooth(64, 40, stack + 12 * w + 6 * f);
            flats = mix(flats, 1 + height * smooth(25, 6, stack + 2 * g), spur);
            p.y = floor(u) + flats + table + .72f * g;
        });
    }
    void ridge() {
        l.open = .49f + .31f * c;
        float height = 62 + 34 * b, back = 201 + 108 * d;
        auto axis = [&](float u) { return (26 + 27 * c) * steady::sin(u / 124 + phase) + 11 * steady::sin(u / 51); };
        walk(l, frame, [&](float t) {
            float v = 585 * t - 286;
            float u = 97 * steady::sin(v / 124) + 26 * steady::sin(v / 61 + phase);
            return Point{u, 8 + 26 * smooth(-248, 0, v) * smooth(302, 47, v), v + axis(u)};
        });
        field([&](Cell& p, float u, float v, float w, float f, float g) {
            float y = v - axis(u) + 16 * f + 5 * g;
            float breach = smooth(16, 106, std::abs(u + 20 * w));
            float lift = mix(25.f, height + 13 * w + 8 * f, breach);
            float face = .44f * smooth(-69, -38, y) + .56f * smooth(-29, -3, y);
            float dip = smooth(back, 0, y + 21 * w);
            float spur = 15 * sq(hump((y + 86 + 22 * w) / 71)) * smooth(-.01f, .85f, f);
            p.y = 9 + 5 * w + 3 * f + 1.3f * g + lift * face * dip + breach * spur;
        });
    }
    void bowls() {
        l.open = .29f + .32f * b;
        int count = 3 + int(2.99f * c);
        float spacing = 536.f / (count - 1);
        auto track = [&](float u) { return 59 * steady::sin(u / 97 + phase) + 23 * steady::sin(u / 53); };
        struct Dell {
            float x, z, r, base;
        };
        Dell dell[5];
        int lake = count / 2;
        for (int i = 0; i < count; ++i) {
            float x = -268 + i * spacing;
            float off = i == lake ? 88.f : ((i % 2) ? 1.f : -1.f) * (41 + 28 * steady::cos(phase + i));
            dell[i] = {x, track(x) + off, spacing * .22f + 74 + 21 * steady::sin(phase + 3 * i),
                       i == lake ? 0.f : 12 + 7 * i + 6 * steady::sin(phase + 2 * i)};
        }
        walk(l, frame, [&](float t) {
            float u = 612 * t - 306;
            float pos = std::clamp((u + 268) / spacing, 0.f, float(count - 1));
            int i = min(count - 2, int(pos));
            float y = mix(dell[i].base, dell[i + 1].base, smooth(0, 1, pos - i));
            return Point{u, 7 + y + 16 * sq(steady::sin(pi * pos)), track(u) - 19 * sq(hump((u - dell[lake].x) / 147))};
        });
        field([&](Cell& p, float u, float v, float w, float f, float g) {
            auto tarn = dell[lake];
            p.water = 0;
            p.bank = len((u - tarn.x) * .79f, v - tarn.z) + 4 * f + 2 * g - (22 + 7 * d);
            float floor = 200;
            float outside = 19 + 13 * w + 7 * f + 2 * g;
            float rim = 0;
            for (int i = 0; i < count; ++i) {
                auto q = dell[i];
                float dist = len(u - q.x + 16 * f, (v - q.z + 23 * w) * .87f) / q.r;
                float rise = smooth(.21f, 1.26f, dist);
                floor = min(floor, q.base + 4 + (50 + 14 * a) * rise);
                rim = max(rim, smooth(2.13f, 1.17f, dist));
            }
            p.y = mix(outside, floor + 6 * w + 6 * f + 1.6f * g, rim);
        });
    }
    void coast() {
        l.sea = true;
        l.open = .51f + .23f * d;
        float amp = 42 + 24 * c, reach = 83 + 26 * b;
        auto head = [&](float v) { return -65 + amp * steady::sin(v / reach + phase) + 28 * steady::sin(v / 41 - phase); };
        auto cliff = [&](float v) { return smooth(.74f, -.44f, steady::sin(v / reach + phase)); };
        walk(l, frame, [&](float t) {
            float v = 572 * t - 286;
            return Point{head(v) + 63 + 10 * steady::cos(v / 72), 10 + 26 * cliff(v) + 11 * smooth(-123, -275, v), v};
        });
        float cape = std::remainder(-pi / 2 - phase, 2 * pi) * reach;
        field([&](Cell& p, float u, float v, float w, float f, float g) {
            float bank = u - head(v) + 10 * w + 7 * f + 3 * g;
            float rock = 17 - len(u - head(cape) + 52, v - cape + 2 * g);
            if (a > .33f) rock = max(rock, 12 - len(u - head(cape) + 72, v - cape - 43 + 3 * g));
            p.water = 0;
            p.bank = max(bank, rock);
            p.bar = 1 - 2 * cliff(v);
            float bluff = (26 + 16 * a) * cliff(v) * smooth(4, 30, bank + 4 * f);
            float moor = 18 + 10 * w + 6 * f + 2 * g + 9 * smooth(84, 217, bank);
            p.y = mix(2.6f + bluff, moor, smooth(27, 128, bank));
            // A projecting start above the first bay.
            p.y = mix(p.y, 2 + 12 * smooth(0, 58, bank), smooth(-206, -282, v) * smooth(132, 48, bank));
            if (rock > 0) p.y = 1.6f + 1.38f * rock;
        });
    }
    void fen() {
        l.open = .54f + .28f * c;
        auto track = [&](float u) { return (34 + 17 * b) * steady::sin(u / 66 + phase) + 19 * steady::sin(u / 33 - phase); };
        walk(l, frame, [&](float t) {
            float u = 610 * t - 305;
            return Point{u, 1.34f + 1.3f * smooth(-231, -292, u), track(u)};
        });
        field([&](Cell& p, float u, float v, float w, float f, float g) {
            float y = v - track(u), dy = std::abs(y);
            float lace = noise(u + 32 * f, v + 36 * w, 86 + 39 * d, k + 84);
            float pools = 24 * (.19f + .18f * b + w + .65f * f + .19f * g);
            float channel = 84 * std::abs(lace) - 5 - 2 * c;
            float water =
                max(min(pools, channel),
                    (24 + 3 * f) * std::sqrt(1 + sq((34 + 17 * b) / 66 * steady::cos(u / 66 + phase) + 19.f / 33 * steady::cos(u / 33 - phase))) -
                        dy);
            for (float j : {-158.f, 0.f, 158.f}) {
                float off = u - j - (24 * w + 13 * f) * smooth(13, 94, dy);
                water = min(water, std::abs(off) - 3 - 2 * a + max(0.f, dy - 106 - 36 * f));
            }
            p.bank = max(water, len(u, v) - 372 - 23 * w - 12 * f);
            p.water = 0;
            p.bar = f;
            p.y = 1.15f + smooth(2, 47, p.bank) * (2.65f + 1.28f * f + 1.02f * w + .65f * g) + .34f * g;
        });
    }
};
}  // namespace
void shape(Land& l, Random& r) {
    Shape s(l, r);
    switch (l.form) {
        case 0:
            s.valley();
            break;
        case 1:
            s.lake();
            break;
        case 2:
            s.woods();
            break;
        case 3:
            s.mountain();
            break;
        case 4:
            s.canyons();
            break;
        case 5:
            s.ridge();
            break;
        case 6:
            s.bowls();
            break;
        case 7:
            s.fen();
            break;
        case 8:
            s.coast();
            break;
        default:
            throw std::invalid_argument("unknown landform");
    }
    l.open = std::clamp(l.open + roll(r, -.2f, .2f), .1f, .9f);
}
}  // namespace land
