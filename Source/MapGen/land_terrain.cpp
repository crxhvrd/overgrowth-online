#include "land.h"
#include <stdexcept>
#include <numeric>

namespace land {
void shape(Land&, Random&);

static float lattice(int x, int z, unsigned k) {
    unsigned h = k + unsigned(x) * 0x8da6b343u + unsigned(z) * 0xd8163841u;
    h = (h ^ (h >> 16)) * 0x7feb352du;
    h = (h ^ (h >> 15)) * 0x846ca68bu;
    return (h >> 8) * (2.f / 16777216) - 1;
}

float noise(float x, float z, float size, unsigned key) {
    // Off-axis lattice. Offset before truncation so negative coordinates interpolate too.
    float u = (.8f * x + .6f * z) / size + 1024, v = (.8f * z - .6f * x) / size + 1024;
    int i = int(u), j = int(v);
    float a = smooth(0, 1, u - i), b = smooth(0, 1, v - j);
    return mix(mix(lattice(i, j, key), lattice(i + 1, j, key), a), mix(lattice(i, j + 1, key), lattice(i + 1, j + 1, key), a), b);
}

float Land::height(float x, float z) const {
    int i = min(510, max(-512, int(x + 512) - 512)), j = min(510, max(-512, int(z + 512) - 512));
    float a = sat(x - i), b = sat(z - j);
    return mix(mix(cell(i, j).y, cell(i + 1, j).y, a), mix(cell(i, j + 1).y, cell(i + 1, j + 1).y, a), b);
}

// Lower envelope of squared distances to sites ordered along a scan line.
// A fractional site keeps its true centre when two banks occupy one pixel.
struct Envelope {
    struct Site {
        float x, c, begin;
        int id;
    };
    Site line[2048];
    int n = 0, index = 0;
    void add(float x, float cost, int id) {
        float c = cost + x * x, b = -1e9f;
        while (n) {
            auto& a = line[n - 1];
            if (a.x == x) {
                if (a.c <= c) return;
                --n;
                continue;
            }
            b = (c - a.c) / ((x - a.x) * 2);
            if (b > a.begin) break;
            --n;
        }
        line[n] = {x, c, n ? b : -1e9f, id};
        ++n;
    }
    const Site& nearest(float x) {
        while (index + 1 < n && line[index + 1].begin <= x) ++index;
        return line[index];
    }
};

// Land without open water gets a pond or two in its low places, in sight of the path: streams need something to run into
static void ponds(Land& l) {
    if (l.form < 2 || l.form > 5) return;
    constexpr float kOwn = 46;  // metres about it that know its level
    struct Site {
        float x, z, y, score;
    };
    vector<Site> sites;
    for (int z = -312; z <= 312; z += 12)
        for (int x = -312; x <= 312; x += 12) {
            float way = 1e9f;
            for (size_t i = 0; i < l.route.path.size(); i += 4) way = min(way, len(x - l.route.path[i].x, z - l.route.path[i].z));
            if (way < 38 || way > 96) continue;
            // (it lies in a hollow: nothing about it is much lower, and there is high ground not far off)
            float low = 1e9f, high = -1e9f, middle = l.height(float(x), float(z)), rough = 0;
            for (int k = 0; k < 24; ++k) {
                const float c = steady::cos(k * .2617994f), s = steady::sin(k * .2617994f);
                for (float d : {9.f, 18.f, 30.f, kOwn}) {
                    const float y = l.height(x + d * c, z + d * s);
                    low = min(low, y);
                    if (d < 20) rough = max(rough, std::abs(y - middle));
                }
                high = max(high, l.height(x + 115 * c, z + 115 * s));
            }
            if (rough > 7) continue;
            sites.push_back({float(x), float(z), min(low, middle) - .35f, 2.1f * max(0.f, middle - low) + rough - .10f * min(60.f, high - middle) + .012f * way});
        }
    std::stable_sort(sites.begin(), sites.end(), [](const Site& a, const Site& b) { return a.score < b.score; });
    vector<Site> chosen;
    for (auto& s : sites) {
        bool near = false;
        for (auto& c : chosen) near |= len(s.x - c.x, s.z - c.z) < 190;
        if (near) continue;
        chosen.push_back(s);
        if (chosen.size() == 2) break;
    }
    for (int i = 0; i < int(chosen.size()); ++i) {
        const auto& s = chosen[i];
        const float r = 11 + 5 * sat(.5f + noise(s.x, s.z, 31, l.key + 210)), turn = 3 * noise(s.x, s.z, 47, l.key + 211), lean = .72f + .2f * i;
        for (int z = max(-H, int(s.z) - 50); z <= min(H - 1, int(s.z) + 50); ++z)
            for (int x = max(-H, int(s.x) - 50); x <= min(H - 1, int(s.x) + 50); ++x) {
                const float d = len(x - s.x, z - s.z);
                if (d > kOwn) continue;
                auto& c = l.cells[at(x, z)];
                const float u = (x - s.x) * steady::cos(turn) + (z - s.z) * steady::sin(turn), v = (z - s.z) * steady::cos(turn) - (x - s.x) * steady::sin(turn);
                c.water = s.y;
                c.bank = len(u * lean, v / lean) - r + 5 * noise(float(x), float(z), 17, l.key + 212) + 1.6f * noise(float(x), float(z), 6, l.key + 213);
            }
    }
}

static void banks(Land& l) {
    if (std::none_of(l.cells.begin(), l.cells.end(), [](const Cell& c) { return c.bank <= 0; })) return;
    vector<float> cost(N * N), distance(N * N, 1e9f);
    // Find sub-metre zero crossings along both grid axes, then the nearest
    // of them in Euclidean distance. This also handles islands and narrow bays.
    for (int flip : {0, 1}) {
        auto addr = [&](int x, int y) { return flip ? x * N + y : y * N + x; };
        for (int y = 0; y < N; ++y) {
            Envelope e;
            for (int x = 1; x < N; ++x) {
                float a = l.cells[addr(x - 1, y)].bank, b = l.cells[addr(x, y)].bank;
                if ((a <= 0) != (b <= 0)) e.add(x - 1 + a / (a - b), 0, 0);
            }
            for (int x = 0; x < N; ++x) cost[x * N + y] = e.n ? sq(x - e.nearest(float(x)).x) : 1e9f;
        }
        for (int x = 0; x < N; ++x) {
            Envelope e;
            for (int y = 0; y < N; ++y)
                if (cost[x * N + y] < 1e9f) e.add(float(y), cost[x * N + y], y);
            if (!e.n) continue;
            for (int y = 0; y < N; ++y) {
                auto& p = e.nearest(float(y));
                float& d = distance[addr(x, y)];
                d = min(d, cost[x * N + p.id] + sq(y - p.x));
            }
        }
    }
    for (int i = 0; i < N * N; ++i) {
        auto& c = l.cells[i];
        c.bank = (c.bank <= 0 ? -1.f : 1.f) * std::sqrt(distance[i]);
    }
}
static void survey(Land& l, Random& r) {
    auto& route = l.route;
    auto& p = route.path;
    int n = int(p.size());
    vector<int> order(n);
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return p[a].x < p[b].x; });
    for (int z = -H; z < H; ++z) {
        Envelope e;
        for (int i : order) e.add(p[i].x, sq(z - p[i].z), i);
        for (int x = -H; x < H; ++x) {
            Cell& c = l.cells[at(x, z)];
            c.step = e.nearest(float(x)).id;
            auto a = p[c.step];
            c.trail = len(x - a.x, z - a.z);
            c.opening = 2000;
        }
    }
    auto distance = [&](int i) { return l.cell(grid(p[i].x), grid(p[i].z)).bank; };
    for (int i = 0; i < n;) {
        if (distance(i) > 0) {
            ++i;
            continue;
        }
        int first = i;
        while (i < n && distance(i) <= 0) ++i;
        route.fords.push_back({(i + first - 1) / 2, (i - first) * .5f});
    }
    if (l.form == 1)  // (low where it nears the lake: its banks are gentle, and what stands above them is worn away)
        for (int i = 0; i < n; ++i) p[i].y = min(p[i].y, 1.4f + .55f * max(0.f, distance(i) - 5));
    int count = std::clamp(n / 94, 7, 10);
    vector<int> station;
    for (int j = 0; j < count; ++j) {
        int centre = j * (n - 1) / (count - 1 + int(route.loop));
        float radius = float(r.range(8, 11));
        for (int delta = 0; delta <= 80; ++delta) {
            int i = centre + (delta % 2 ? 1 : -1) * ((delta + 1) / 2);
            if (i < 0 || i >= n) continue;
            float room = distance(i) - radius;
            if (room < (l.form == 7 ? 10 : 17)) continue;
            bool free = true;
            for (auto& a : route.clearings)
                if (len(p[i].x - a.centre.x, p[i].z - a.centre.z) < 48) free = false;
            if (!free) continue;
            if (l.sea || l.form == 6 || l.form == 1) p[i].y = min(p[i].y, (room - 4) * (l.sea ? 1.37f : l.form == 1 ? .55f : .77f));
            route.clearings.push_back({p[i], radius});
            station.push_back(i);
            break;
        }
    }
    for (auto& q : p)
        if (q.y < 0) q.y = l.height(q.x, q.z);
    // Group bench samples before limiting the grade. Propagating the
    // bound in both directions keeps a whole clearing on one level.
    auto wrap = [&](int i) { return route.loop ? (i + n) % n : std::clamp(i, 0, n - 1); };
    vector<float> limit(n, .173f);
    for (int k = 0; k < int(station.size()); ++k) {
        int i = station[k], width = int(route.clearings[k].radius) + 4;
        for (int j = -width; j <= width; ++j) {
            p[wrap(i + j)].y = p[i].y;
            if (j < width) limit[wrap(i + j)] = 0;
        }
    }
    for (int j = 0; j < 2 * n; ++j) {
        int i = wrap(j % n);
        auto& q = p[wrap(i + 1)];
        q.y = min(q.y, p[i].y + limit[i]);
    }
    for (int j = 2 * n - 1; j >= 0; --j) {
        int i = j % n;
        p[i].y = min(p[i].y, p[wrap(i + 1)].y + limit[i]);
    }
    for (int j = 0; j < int(station.size()); ++j) route.clearings[j].centre = p[station[j]];
    for (int z = -H; z < H; ++z)
        for (int x = -H; x < H; ++x) {
            auto& c = l.cells[at(x, z)];
            for (auto& a : route.clearings) c.opening = min(c.opening, len(x - a.centre.x, z - a.centre.z) - a.radius);
        }
}

// A few swallow holes let enclosed upland basins keep their own base
// levels. Pick actual minima, widely separated, before erosion.
static void outlets(Land& l) {
    if (l.form == 0 || l.form == 1 || l.form == 7 || l.sea) return;
    vector<int> low;
    for (int z = -382; z <= 382; ++z)
        for (int x = -382; x <= 382; ++x) {
            int i = at(x, z);
            auto& c = l.cells[i];
            if (c.bank < 45 || c.trail < 24) continue;
            if (c.y < l.cells[i - 1].y && c.y < l.cells[i + 1].y && c.y < l.cells[i - N].y && c.y < l.cells[i + N].y) low.push_back(i);
        }
    std::stable_sort(low.begin(), low.end(), [&](int a, int b) { return l.cells[a].y < l.cells[b].y; });
    for (int i : low) {
        bool near = false;
        for (int j : l.sinks)
            if (sq(float(i % N - j % N)) + sq(float(i / N - j / N)) < sq(117)) near = true;
        if (!near) l.sinks.push_back(i);
        if (l.sinks.size() == 16) break;
    }
    if (l.sinks.empty()) l.sinks.push_back(at(0, 0));
}

// Priority flood from every open water cell and swallow hole. Buckets are exact elevations in PNG units.
// Parents precede their children even on flats. The reverse order integrates catchment area.
// Coarse passes drive erosion. At full resolution the spill level becomes the final surface.
static vector<float> drainage(Land& l, int step, vector<int>* parents = nullptr) {
    int n = N / step;
    vector<int> to(n * n, -1), next(n * n), order;
    vector<int> head(65536, -1);
    vector<float> area(n * n, 1), bed(n * n);
    order.reserve(n * n);
    auto insert = [&](int i, int parent, int spill) {
        int x = i % n * step - H, z = i / n * step - H;
        int level = max(spill, int(l.cell(x, z).y * 160 + 22400.5f));
        bed[i] = (level - 22400) / 160.f;
        next[i] = head[level];
        head[level] = i;
        to[i] = parent;
    };
    for (int i = 0; i < n * n; ++i)
        if (l.cell(i % n * step - H, i / n * step - H).bank <= 0) insert(i, i, 0);
    for (int j : l.sinks) {
        int i = (N - 1 - j / N) / step * n + j % N / step;
        if (to[i] < 0) insert(i, i, 0);
    }
    for (int h = 0; h < 65536; ++h) {
        while (head[h] >= 0) {
            int i = head[h];
            head[h] = next[i];
            order.push_back(i);
            int u = i % n, v = i / n;
            for (int b = max(0, v - 1); b <= min(n - 1, v + 1); ++b)
                for (int a = max(0, u - 1); a <= min(n - 1, u + 1); ++a)
                    if (to[b * n + a] < 0) insert(b * n + a, i, h);
        }
    }
    vector<float> cut(n * n);
    for (int p = n * n - 1; p >= 0; --p) {
        int i = order[p], j = to[i];
        if (i != j) area[j] += area[i];
        if (step == 1) {
            Cell& c = l.cells[at(i % n - H, i / n - H)];
            c.y = bed[i];
            c.runoff = sat((std::sqrt(area[i]) - 2) * .065f);
        } else if (i != j) {
            float slope = (bed[i] - bed[j]) / step;
            float creep = 0;
            if (i % n && i % n < n - 1 && i >= n && i < n * (n - 1))
                creep = bed[i] - .25f * (bed[i + 1] + bed[i - 1] + bed[i + n] + bed[i - n]);
            cut[i] = min(1.35f, slope * .42f * std::sqrt(area[i])) + .32f * creep;
        }
    }
    if (parents) parents->swap(to);
    return cut;
}

static void erode(Land& l) {
    constexpr int n = N / 4;
    for (int pass = 0; pass < 3; ++pass) {
        auto cut = drainage(l, 4);
        // Local slope diffusion also spreads incision to the walls of each small channel.
        for (int i = n + 1; i < n * (n - 1) - 1; ++i) cut[i] = .4f * cut[i] + .15f * (cut[i - 1] + cut[i + 1] + cut[i - n] + cut[i + n]);
        for (int z = 0; z < N; ++z)
            for (int x = 0; x < N; ++x) {
                int i = min(n - 2, z / 4) * n + min(n - 2, x / 4);
                float a = (x % 4) * .25f, b = (z % 4) * .25f;
                Cell& c = l.cells[at(x - H, z - H)];
                c.y -= smooth(6, 35, c.bank) * mix(mix(cut[i], cut[i + 1], a), mix(cut[i + n], cut[i + n + 1], a), b);
            }
    }
}

// On steep ground compress the middle of each bed into a short riser.
// Leave a little of the old gradient on the shelves for runoff. Use the
// unmodified neighbourhood throughout so a shelf can't propagate downhill.
static void terraces(Land& l) {
    vector<float> bed(N * N);
    float period = 32 + float(l.key % 6);
    for (int z = -H; z < H; ++z)
        for (int x = -H; x < H; ++x) {
            const auto& c = l.cell(x, z);
            float dx = l.height(x + 11.f, float(z)) - l.height(x - 11.f, float(z));
            float dz = l.height(float(x), z + 11.f) - l.height(float(x), z - 11.f);
            float slope = len(dx, dz) / 22;
            float strength = smooth(.67f, 1.17f, slope) * smooth(13, 37, c.trail) * smooth(5, 23, c.opening) * smooth(12, 26, c.bank);
            float y = c.y;
            if (strength > 0) {
                float datum = x * l.dip + 6 * noise(float(x), float(z), 112, l.key + 27);
                float phase = (y - datum) / period;
                phase -= std::floor(phase);
                y += strength * .49f * period * (smooth(.41f, .71f, phase) - phase);
                // Interrupt long scarps with a softer, wooded drainage crease.
                float notch = std::abs(noise(float(x), float(z), 76, l.key + 104));
                float gully = smooth(.19f, .01f, notch);
                y = mix(y, c.y - 5 * gully, strength * gully);
                y = std::clamp(y, c.low + .5f, c.low + 178);
            }
            bed[at(x, z)] = y;
        }
    for (int i = 0; i < N * N; ++i) l.cells[i].y = bed[i];
}

// Use the first flood's contributing areas. The second flood resolves
// drainage after the hummocks, contour steps and tributaries are cut.
static void microrelief(Land& l) {
    for (int z = -H; z < H; ++z)
        for (int x = -H; x < H; ++x) {
            auto& c = l.cells[at(x, z)];
            float allow = smooth(4, 13, c.trail) * smooth(2, 9, c.opening) * smooth(6, 21, c.bank) * smooth(4, 10, c.brook);
            if (allow == 0) continue;
            float s = c.slope;
            float patch = noise(float(x), float(z), 21, l.key + 105);
            float small = noise(float(x), float(z), 5, l.key + 106);
            float hill = smooth(.09f, .49f, s);
            float damp = sat(.53f + patch + .41f * c.runoff - .004f * (c.y - c.low));
            float hummock = .54f * damp * smooth(-.34f, .81f, small);
            float slump = .53f * small * smooth(.04f, .74f, patch);
            float ripple = .23f * steady::sin(1.49f * c.y + patch * 3) * smooth(.46f, -.22f, patch);
            float change = mix(hummock, slump + ripple, hill) - .45f * c.runoff * hill;
            c.y += allow * smooth(1.03f, .72f, s) * std::clamp(change, -.78f, .78f);
        }
}

// Sand that the wind has laid down. Behind a low coast it stands in dunes, one row along the beach and broken ones after it, till the
// moor's own grass closes over them. In a canyon it lies on the floor, deepest at the foot of the walls
static void drifts(Land& l) {
    if (l.blown <= 0) return;
    constexpr int kStep = 4, n = N / kStep;
    vector<float> high, low;
    if (!l.sea) {
        // The lowest and highest ground about each place
        high.resize(n * n);
        low.resize(n * n);
        for (int z = 0; z < n; ++z)
            for (int x = 0; x < n; ++x) high[z * n + x] = low[z * n + x] = l.cell(x * kStep - H, z * kStep - H).y;
        auto widen = [&](vector<float>& v, int reach, bool most) {
            for (int across : {1, n}) {
                const vector<float> from = v;
                for (int i = 0; i < n * n; ++i) {
                    const int at = across == 1 ? i % n : i / n;
                    for (int j = max(-reach, -at); j <= min(reach, n - 1 - at); ++j) v[i] = most ? max(v[i], from[i + j * across]) : min(v[i], from[i + j * across]);
                }
            }
        };
        widen(high, 9, true);
        widen(low, 4, false);
    }
    auto coarse = [&](const vector<float>& v, int x, int z) {
        const int i = min(n - 2, (x + H) / kStep), j = min(n - 2, (z + H) / kStep);
        const float a = sat(float(x + H) / kStep - i), b = sat(float(z + H) / kStep - j);
        return mix(mix(v[j * n + i], v[j * n + i + 1], a), mix(v[(j + 1) * n + i], v[(j + 1) * n + i + 1], a), b);
    };
    for (int z = -H; z < H; ++z)
        for (int x = -H; x < H; ++x) {
            auto& c = l.cells[at(x, z)];
            const float u = float(x), v = float(z), broad = noise(u, v, 58, l.key + 122), middle = noise(u, v, 19, l.key + 123), small = noise(u, v, 8, l.key + 124);
            const float off = smooth(5, 19, c.trail) * smooth(2, 16, c.opening) * smooth(3, 10, c.brook);
            if (l.sea) {
                if (c.bank < 8 || c.bank > 130) continue;
                const float ends = 60 + 26 * l.blown + 24 * broad + 9 * middle;
                const float here = smooth(15, 26, c.bank) * smooth(ends, ends - 30, c.bank) * smooth(-.25f, .35f, c.bar) * smooth(1.05f, .6f, c.slope) *
                                   sat(1.9f * l.sand + .75f * noise(u, v, 140, l.key + 90) - .35f);
                if (here <= 0) continue;
                const float first = 1.7f * max(0.f, 1 - sq((c.bank - 31 - 7 * broad - 3 * middle) / 11)) * (.65f + .5f * small);
                const float later = 2.7f * smooth(-.12f, .62f, middle + .3f * small) * smooth(30, 46, c.bank);
                c.y += off * here * (l.blown * (first + later) + .42f * smooth(-.1f, .5f, l.tussock(x, z)));
                c.drift = here * mix(1.f, .8f + .5f * middle, smooth(34, 60, c.bank));
            } else {
                // (a floor: low ground with something high beside it. A brow or a table has nothing above it)
                const float wall = coarse(high, x, z) - c.y, over = c.y - coarse(low, x, z);
                const float floor = smooth(9, 24, wall) * smooth(9, 3, over) * smooth(.74f, .34f, c.slope + .10f * middle + .08f * small) * smooth(1, 4, c.bank);
                if (floor <= 0) continue;
                c.drift = floor * sat(l.blown * (.62f + .30f * smooth(20, 36, wall)) + .75f * broad + .35f * middle + .12f * small - .05f);
                c.y += off * c.drift * (.35f * smooth(-.3f, .6f, middle) + .20f * smooth(-.1f, .5f, l.tussock(x, z)));
            }
            c.drift = sat(c.drift) * smooth(.5f, 2.5f, c.brook);
        }
}

// Follow the priority flood parents down the most persistent tributary in
// each side basin. Short-circuit stair steps and meanders smaller than a box.
static Brook catchment(const Land& l, const vector<int>& parents, int sector, int count, int shortest) {
    vector<Point> line, best;
    float highest = 0;
    for (int z = -350; z <= 350; z += 6)
        for (int x = -350; x <= 350; x += 6) {
            if (l.cell(x, z).bank < 53) continue;
            if (count > 1 && (x > 0) + 2 * (z > 0) != sector) continue;
            int i = (z + H) * N + x + H;
            line.clear();
            float score = 0;
            int across = 0;  // steps on the path: over it once, not along it
            for (int j = 0; j < 340; ++j) {
                int u = i % N - H, v = i / N - H;
                auto& c = l.cell(u, v);
                if (std::abs(v) > 360 || std::abs(u) > 360 || c.opening < 14 || (l.form < 2 && c.trail < 16) || c.brook < 25) break;
                if (c.trail < 9 && ++across > 26) break;
                line.push_back({float(u), c.y, float(v)});
                if (c.bank <= 0) {
                    if (j > shortest && score > highest) {
                        best = line;
                        highest = score;
                    }
                    break;
                }
                score += .27f + c.runoff - (j > 185 ? 1.2f : 0);
                if (parents[i] == i) break;
                i = parents[i];
            }
        }
    Brook b;
    if (best.empty()) return b;
    std::reverse(best.begin(), best.end());
    for (int i = 0; i < int(best.size()); i += 4) {
        Point p = best[i];
        if (i && i + 3 < int(best.size())) {
            p.x = p.z = 0;
            for (int j = -3; j <= 3; ++j) {
                p.x += best[i + j].x / 7;
                p.z += best[i + j].z / 7;
            }
        }
        if (i == 0)
            p.y = l.cell(grid(p.x), grid(p.z)).water;
        else {
            auto q = b.bed.back();
            float d = len(p.x - q.x, p.z - q.z);
            if (d < 2.7f) continue;
            float y = max(q.y + .003f * d, max(l.cell(grid(p.x), grid(p.z)).water + .11f, l.height(p.x, p.z) - .22f));
            p.y = y;
        }
        b.bed.push_back(p);
    }
    // (where it comes back beside itself it has cut through: two of its beds side by side would have a wall between them)
    for (int i = 0; i + 2 < int(b.bed.size()); ++i)
        for (int j = int(b.bed.size()) - 1; j > i + 1; --j)
            if (len(b.bed[j].x - b.bed[i].x, b.bed[j].z - b.bed[i].z) < (j == i + 2 ? 4.5f : 7.5f)) {
                b.bed.erase(b.bed.begin() + i + 1, b.bed.begin() + j);
                break;
            }
    // Water from the spring to the river: a thread at the top, wider on its way, with pools where it is level
    const int n = int(b.bed.size());
    b.wet = n - 1;
    for (int i = 0; i < n; ++i)
        b.half.push_back(mix(1.14f, .56f, smooth(0, 1, float(i) / max(1, n - 1))) *
                         (1 + .3f * noise(b.bed[i].x, b.bed[i].z, 9, l.key + 121)));
    for (int i = 4; i + 8 < n; i += 10) {
        int best = i;
        auto fall = [&](int j) {
            return (b.bed[j + 1].y - b.bed[j - 1].y) / len(b.bed[j + 1].x - b.bed[j - 1].x, b.bed[j + 1].z - b.bed[j - 1].z);
        };
        for (int j = i; j < i + 6; ++j)
            if (fall(j) < fall(best)) best = j;
        if (b.pool < 0) b.pool = best;
        if (fall(best) > .12f) continue;
        for (int j = -1; j <= 1; ++j) b.half[best + j] += j ? .35f : .9f;
    }
    return b;
}

// Through the surveyed points in curves, the drop between two gathered into short falls with stiller water between
static void trace(Land& l, Brook& b) {
    const int n = int(b.bed.size());
    auto at = [&](int i) { return b.bed[std::clamp(i, 0, n - 1)]; };
    float along = 0;
    auto add = [&](float x, float y, float z, float half) {
        if (!b.line.empty()) along += len(x - b.line.back().x, z - b.line.back().z);
        b.line.push_back({x, y, z, half, along});
    };
    {  // out into the river, under its surface
        Point a = at(0), c = at(1);
        float d = len(a.x - c.x, a.z - c.z), dx = (a.x - c.x) / d, dz = (a.z - c.z) / d;
        for (float t = 3; t > .3f; t -= .5f) add(a.x + dx * t, a.y - .022f * t, a.z + dz * t, b.half[0] + .12f * t);
    }
    for (int i = 0; i + 1 < n; ++i) {
        const Point p = at(i - 1), a = at(i), c = at(i + 1), q = at(i + 2);
        const int steps = max(2, int(std::ceil(len(c.x - a.x, c.z - a.z) * 2)));
        for (int k = 0; k < steps + (i + 2 == n); ++k) {
            const float t = float(k) / steps, t2 = t * t, t3 = t2 * t;
            auto curve = [&](float p0, float p1, float p2, float p3) {
                return .5f * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 + (3 * p1 - p0 - 3 * p2 + p3) * t3);
            };
            const float x = curve(p.x, a.x, c.x, q.x), z = curve(p.z, a.z, c.z, q.z);
            const float wander = .34f * noise(x, z, 4.3f, l.key + 122) * smooth(0, 3, float(min(i, n - 2 - i)));
            const float d = max(.01f, len(c.x - a.x, c.z - a.z));
            add(x - wander * (c.z - a.z) / d, mix(a.y, c.y, mix(t, smooth(.28f, .72f, t), .62f)), z + wander * (c.x - a.x) / d,
                mix(b.half[i], b.half[i + 1], smooth(0, 1, t)));
        }
    }
}

bool Land::stream(float x, float z, float* edge, float* bed) const {
    if (course.empty() || std::abs(x) > 500 || std::abs(z) > 500) return false;
    float best = 1e9f;
    const int i = grid(x), j = grid(z);
    int last = -1;
    for (int v = -1; v <= 1; ++v)
        for (int u = -1; u <= 1; ++u) {
            const int id = course[at(i + u, j + v)];
            if (id < 0 || id == last) continue;
            last = id;
            auto& line = brooks[id >> 16].line;
            for (int k = max(1, (id & 65535) - 3); k <= min(int(line.size()) - 1, (id & 65535) + 3); ++k) {
                auto &a = line[k - 1], &c = line[k];
                const float dx = c.x - a.x, dz = c.z - a.z, t = sat(((x - a.x) * dx + (z - a.z) * dz) / max(1e-6f, dx * dx + dz * dz));
                const float d = len(x - a.x - t * dx, z - a.z - t * dz), half = mix(a.half, c.half, t);
                if (d - half >= best) continue;
                best = d - half;
                const float deep = sat(half - .74f), top = line.back().along - mix(a.along, c.along, t);
                *edge = best;
                // (at the spring the gravel comes up over the water)
                *bed = mix(a.y, c.y, t) - .24f - .12f * deep - .16f * smooth(.4f, 1.6f, (c.y - a.y) / max(.1f, c.along - a.along)) +
                       .34f * smooth(1.1f, .2f, top) + smooth(-.68f, .69f, best) * (.51f + .12f * deep);
            }
        }
    return best < 1e8f;
}

static void tributaries(Land& l, const vector<int>& parents) {
    vector<float> distance(N * N, 1e5f);
    l.course.assign(N * N, -1);
    if (l.form != 7) {  // (the fen is water all over)
        int count = l.form == 0 || l.sea ? 4 : l.form == 1 || l.form == 6 ? 2 : 3;
        for (int j = 0; j < count; ++j) {
            auto b = catchment(l, parents, j, l.form == 0 ? 4 : 1, l.form < 2 ? 46 : 34);
            if (b.wet < 3) continue;
            trace(l, b);
            const int brook = int(l.brooks.size());
            for (int i = 1; i < int(b.line.size()); ++i) {
                auto a = b.line[i - 1], p = b.line[i];
                float dx = p.x - a.x, dz = p.z - a.z;
                for (int z = grid(min(p.z, a.z)) - 6; z <= grid(max(p.z, a.z)) + 6; ++z)
                    for (int x = grid(min(p.x, a.x)) - 6; x <= grid(max(p.x, a.x)) + 6; ++x) {
                        int j = at(x, z);
                        auto& c = l.cells[j];
                        float t = sat(((x - a.x) * dx + (z - a.z) * dz) / (dx * dx + dz * dz));
                        float d = len(x - a.x - t * dx, z - a.z - t * dz);
                        d -= mix(a.half, p.half, t);
                        if (d >= distance[j]) continue;
                        distance[j] = d;
                        l.course[j] = brook << 16 | i;
                        if (c.bank > 0) c.brook = d;
                    }
            }
            l.brooks.push_back(std::move(b));
        }
    }
    // Blend the shelves back into the original hill, then flood again. No
    // isolated sinks or clipped outlet at the join to the main river.
    for (int j = 0; j < N * N; ++j) {
        auto& c = l.cells[j];
        float edge, bed;
        if (c.brook < 3.5f && l.stream(float(j % N - H), float(H - 1 - j / N), &edge, &bed))
            c.y = mix(max(c.water + .075f, bed), c.y, smooth(.57f, 3.5f, c.brook));
    }
}

// Which shores are sand: most coasts, many lakes, some rivers (their bars above all), the canyons' floors; never a fen
static float sands(uint64_t seed, int form) {
    Random r({seed}, mapgen::kStreamSand);
    const int one = r.range(0, 99);
    const float much = roll(r);
    switch (form) {
    case 8: return one < 82 ? .75f + .25f * much : 0;
    case 1: return one < 66 ? .5f + .4f * much : 0;
    case 0: return one < 60 ? .4f + .3f * much : 0;
    case 4: return one < 80 ? .5f + .3f * much : 0;
    case 7: return 0;
    default: return one < 40 ? .4f + .3f * much : 0;
    }
}

// And what the wind has made of it: dunes behind most sandy coasts, sand on most canyons' floors, with or without a pond in them
static float blows(uint64_t seed, int form, float sand) {
    Random r({seed, 1}, mapgen::kStreamSand);
    const int one = r.range(0, 99);
    const float much = roll(r);
    if (form == 8) return sand > 0 && one < 88 ? .6f + .4f * much : 0;
    return form == 4 && one < 92 ? .55f + .45f * much : 0;
}

float Land::sandy(int x, int z) const {
    const Cell& c = cell(x, z);
    if (c.drift > 0) return max(c.drift, shoreSand(x, z));
    return shoreSand(x, z);
}

float Land::shoreSand(int x, int z) const {
    const Cell& c = cell(x, z);
    if (sand <= 0 || c.bank == Dry) return 0;
    const float wide = (sea ? 30 : 20) * (.35f + .65f * sand) + 3 * noise(float(x), float(z), 23, key + 91);
    return sat(1.9f * sand + .75f * noise(float(x), float(z), 140, key + 90) + (sea ? 0 : .5f * c.bar) - (sea ? .55f : .38f)) * smooth(wide, wide * .6f, c.bank);
}

static void road(Land& l) {
    auto& route = l.route;
    auto& path = route.path;
    int n = int(path.size());
    for (int z = -H; z < H; ++z)
        for (int x = -H; x < H; ++x) {
            auto& c = l.cells[at(x, z)];
            int i = c.step;
            auto p = path[i];
            float width = std::clamp(19.f + std::abs(p.y - c.y) * 1.18f, 24.f, 77.f);
            if (c.trail < width || c.opening < 24) {
                auto a = path[i ? i - 1 : route.loop ? n - 1 : 0], b = path[i + 1 < n ? i + 1 : route.loop ? 0 : n - 1];
                float t = ((x - p.x) * (b.x - a.x) + (z - p.z) * (b.z - a.z)) / max(.1f, sq(b.x - a.x) + sq(b.z - a.z));
                float h = p.y + std::clamp(t, -.5f, .5f) * (b.y - a.y);
                float weight = smooth(width, 5, c.trail);
                c.y = mix(c.y, h, weight);
                if (c.opening < 24)
                    for (auto& clearing : route.clearings) {
                        auto q = clearing.centre;
                        float d = len(q.x - x, q.z - z) - clearing.radius;
                        c.y = mix(c.y, q.y, smooth(24, 2, d) * max(smooth(3, 6, c.trail), smooth(3, 2, d)));
                    }
            }
            if (c.bank == Dry || c.water < -80) continue;
            float d = c.bank;
            float near = smooth(15, 4, min(c.trail, c.opening));
            if (d <= 0) {
                float depth = min(.28f, -d * .194f);
                float deep = l.form == 7 ? .48f : l.form == 0 ? .94f : l.form > 1 && l.form < 6 ? 1.35f : 3.65f;
                c.y = c.water - depth - (1 - near) * (deep - .28f) * smooth(1.4f, deep * 2 + 3, -d);
            } else {
                float h = max(.09f, c.y - c.water);
                // (a beach of sand is flatter and goes farther up; past its first metres low hummocks, off the path)
                const float beach = l.sandy(x, z) * (l.sea ? 1.f : .75f) * smooth(24, 40, min(c.trail, c.opening));
                float sand = mix(1.15f - .29f * c.bar, 1.33f, near) + .5f * beach;
                float shore = min(sand, d * mix(.148f, d < 5 ? .115f : (.575f + .06f * (d - 5)) / d, beach));
                shore += beach * smooth(7, 14, d) * (.30f * noise(float(x), float(z), 12, l.key + 92) + .13f * noise(float(x), float(z), 5, l.key + 93));
                float reach = mix(17, 10, near) * (1 + .85f * beach);
                if (c.opening < 2 && d >= 7.5f) shore = h;
                c.y = c.water + mix(shore, min(h, 1.3f * d), smooth(4, reach, d));
            }
        }
}

static void slopes(Land& l) {
    for (int z = -H; z < H; ++z)
        for (int x = -H; x < H; ++x)
            l.cells[at(x, z)].slope = len(l.cell(min(511, x + 3), z).y - l.cell(max(-512, x - 3), z).y,
                                          l.cell(x, min(511, z + 3)).y - l.cell(x, max(-512, z - 3)).y) /
                                      6;
}

// Lift the continuation of each side in soft, unequal wooded swells.
// Wooded swells towards the map's end, their foot anywhere but on a line, each side of another height
static void swells(Land& l) {
    if (l.form == 0) return;  // (its hills are high enough)
    for (int z = -H; z < H; ++z)
        for (int x = -H; x < H; ++x) {
            const float e = steady::pow(steady::pow(std::abs(float(x)), 5.f) + steady::pow(std::abs(float(z)), 5.f), .2f);
            if (e < 285) continue;
            auto& c = l.cells[at(x, z)];
            if (c.bank <= 0) continue;
            const float foot = 374 + 85 * noise(float(x), float(z), 190, l.key + 194) + 30 * noise(float(x), float(z), 76, l.key + 195);
            const float high = 13 + 26 * sat(.5f + .9f * noise(float(x), float(z), 340, l.key + 196)) + 6 * noise(float(x), float(z), 58, l.key + 197);
            c.y += high * smooth(foot, foot + 105, e) * (l.form == 7 ? .6f : 1) * (l.sea ? smooth(50, 150, c.bank) : smooth(6, 60, c.bank)) * smooth(24, 80, c.trail);
        }
}

static void margin(Land& l) {
    constexpr int radius = 390, side = 2 * radius, count = 4 * side;
    // One profile around the whole square, so the corners share a crest.
    auto edge = [=](int x, int z) {
        if (z == -radius) return x + radius;
        if (x == radius) return side + z + radius;
        if (z == radius) return 2 * side + radius - x;
        return 3 * side + radius - z;
    };
    vector<float> profile(count), crest(count), mean(count);
    for (int i = 0; i < count; ++i) {
        int s = i / side, t = i % side - radius;
        int x = s == 0 ? t : s == 1 ? radius : s == 2 ? -t : -radius;
        int z = s == 0 ? -radius : s == 1 ? t : s == 2 ? radius : -t;
        profile[i] = max(l.cell(x, z).y, l.cell(std::clamp(x, -wall, wall), std::clamp(z, -wall, wall)).y);
    }
    // (each height carried on both ways as far as its slope reaches: cut off at 72 m it ended in a straight wall out to the horizon)
    crest = profile;
    for (int i = 0; i < 2 * count; ++i) crest[(i + 1) % count] = max(crest[(i + 1) % count], crest[i % count] - .27f);
    for (int i = 2 * count; i > 0; --i) crest[(i - 1) % count] = max(crest[(i - 1) % count], crest[i % count] - .27f);
    for (int i = 0; i < count; ++i)
        for (int j = -72; j <= 72; ++j) mean[i] += profile[(i + j + count) % count] / 145;
    for (int z = -H; z < H; ++z)
        for (int x = -H; x < H; ++x) {
            const int r = max(std::abs(x), std::abs(z));
            // (the foot of the last hills: round at the corners, now near, now far, never the map's own square)
            const float e = steady::pow(steady::pow(std::abs(float(x)), 5.f) + steady::pow(std::abs(float(z)), 5.f), .2f);
            if (e <= 384) continue;
            auto& c = l.cells[at(x, z)];
            if (l.sea && c.bank <= 0) continue;
            float a = noise(float(x), float(z), 184, l.key + 191), b = noise(float(x), float(z), 69, l.key + 192);
            float rise = 27 + 6 * a + 3 * b + 5 * steady::sin(x * .006f + z * .01f);
            const float out = r < radius ? float(radius) / r : 1;  // (inside the square, at its corners: the nearest point of it)
            const float lean = 26 * noise(float(x), float(z), 120, l.key + 198) * smooth(384, 470, e);
            auto pin = [&](float v) { return std::clamp(int(std::floor(v + .5f)), -radius, radius); };
            int px = pin(x * out + (std::abs(z) >= std::abs(x) ? lean : 0)), pz = pin(z * out + (std::abs(x) > std::abs(z) ? lean : 0));
            if (std::abs(x) > std::abs(z)) px = x > 0 ? radius : -radius;
            else pz = z > 0 ? radius : -radius;
            int i = edge(px, pz) % count;
            const float hills = 13 * noise(float(x), float(z), 118, l.key + 199) + 6 * noise(float(x), float(z), 47, l.key + 200);
            float target = max(crest[i] + (l.form == 0 ? 13 : 9) + 3 * b, mean[i] + .72f * rise) + hills;
            const float foot = 384 + 46 * sat(.45f + .9f * noise(float(x), float(z), 88, l.key + 201) + .35f * noise(float(x), float(z), 33, l.key + 202));
            float weight = smooth(foot, foot + 104 + 34 * a, e) * smooth(1, 29, c.bank) * smooth(12, 60, c.trail);
            c.y = mix(c.y, max(target, c.y * .19f + target * .81f), weight);
        }
}
// Bound the grade using the lower envelope of eight-direction cones.
static void weather(Land& l) {
    for (int s : {1, -1})
        for (int j = 0; j < N * N; ++j) {
            int i = s > 0 ? j : N * N - 1 - j;
            auto& c = l.cells[i];
            float grade = l.form == 2 || l.form == 7 ? .74f : l.form == 1 || l.form == 6 ? .91f : 1.98f;
            bool left = j % N > 0, right = j % N < N - 1;
            if (left) c.y = min(c.y, l.cells[i - s].y + grade);
            if (j >= N) {
                c.y = min(c.y, l.cells[i - s * N].y + grade);
                if (left) c.y = min(c.y, l.cells[i - s * (N + 1)].y + grade * 1.33f);
                if (right) c.y = min(c.y, l.cells[i - s * (N - 1)].y + grade * 1.33f);
            }
        }
}

// The land was worn down after the brooks were laid: set them into it again, or they run along walls of their own
static void settleBrooks(Land& l) {
    for (auto& b : l.brooks) {
        for (int i = int(b.line.size()) - 1; i >= 0; --i) {
            auto& p = b.line[i];
            // (the lowest ground beside it, so that no bank is cut through)
            float y = l.height(p.x, p.z);
            for (int k = 0; k < 8; ++k) y = min(y, l.height(p.x + (p.half + .8f) * steady::cos(k * .785398f), p.z + (p.half + .8f) * steady::sin(k * .785398f)));
            if (l.cell(grid(p.x), grid(p.z)).bank > 2) p.y = min(p.y, y + .1f);
            if (i + 1 < int(b.line.size())) p.y = min(p.y, b.line[i + 1].y - .0015f);
        }
        for (auto& q : b.bed) {  // (the surveyed points lie on the line)
            float best = 1e9f;
            for (auto& p : b.line)
                if (sq(p.x - q.x) + sq(p.z - q.z) < best) {
                    best = sq(p.x - q.x) + sq(p.z - q.z);
                    q.y = p.y;
                }
        }
    }
    for (int j = 0; j < N * N; ++j) {
        auto& c = l.cells[j];
        float edge, bed;
        if (c.brook < 3.5f && l.stream(float(j % N - H), float(H - 1 - j / N), &edge, &bed)) c.y = min(c.y, mix(max(c.bank < 8 ? c.water + .00625f : -1e9f, bed), c.y, smooth(.57f, 3.5f, c.brook)));
    }
    drainage(l, 1);
}

static void vistas(Land& l) {
    auto& r = l.route;
    for (auto& a : r.clearings) a.centre.y = l.height(a.centre.x, a.centre.z);
    float best = -1;
    for (int i = 0; i < int(r.path.size()); ++i) {
        auto& p = r.path[i];
        p.y = l.height(p.x, p.z);
        if (i) {
            auto q = r.path[i - 1];
            float d = len(q.x - p.x, q.z - p.z);
            r.length += d;
            r.maxSlope = max(r.maxSlope, std::abs(q.y - p.y) / d);
        }
        if (i % 5) continue;
        float view = 0;
        for (int j = 0; j < 24; ++j) {
            float x = steady::cos(j * .2617994f), z = steady::sin(j * .2617994f), angle = -10;
            for (int d = 6; d <= 336; d += 6) {
                float u = p.x + d * x, v = p.z + d * z;
                if (max(std::abs(u), std::abs(v)) > 460) break;
                auto& c = l.cell(grid(u), grid(v));
                float h = (max(c.y, c.water) - p.y - 1.7f) / d;
                if (h >= angle) view += 1.f + float(d) * .005f;
                angle = max(angle, h);
            }
        }
        if (view > best) {
            best = view;
            r.high = i;
        }
    }
    r.edge = int(r.path.size() / 4);
}
Land terrain(uint64_t seed, int form) {
    Land l{};
    Random r({seed}, mapgen::kStreamLand);
    l.seed = seed;
    l.key = r.next();
    l.form = form < 0 ? int(seed % Forms) : form;
    l.sand = sands(seed, l.form);
    l.blown = blows(seed, l.form, l.sand);
    l.cells.resize(N * N);
    shape(l, r);
    ponds(l);
    banks(l);
    survey(l, r);
    swells(l);
    outlets(l);
    erode(l);
    road(l);
    if (l.form != 1 && l.form != 2 && l.form != 6 && l.form != 7) terraces(l);
    vector<int> parents;
    drainage(l, 1, &parents);
    tributaries(l, parents);
    slopes(l);
    microrelief(l);
    slopes(l);
    drifts(l);
    weather(l);
    // Closing the outer divide can raise the spill level of an inner dell.
    for (int pass = 0; pass < 2; ++pass) {
        margin(l);
        weather(l);
        drainage(l, 1);
    }
    settleBrooks(l);
    slopes(l);
    for (auto& c : l.cells) c.drift *= l.sea ? smooth(1.35f, .85f, c.slope) : smooth(.95f, .65f, c.slope);  // (it doesn't stay on what is steeper)
    vistas(l);
    return l;
}
}  // namespace land
