#include "../../Source/MapGen/land.h"
#include "../../Source/MapGen/map_png.h"
#include <chrono>
#include <cstdio>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <stdexcept>
namespace land {
void overview(const Land&, uint8_t*, int, int);
namespace {
using Clock = std::chrono::steady_clock;
namespace fs = std::filesystem;
void require(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(why);
}

template <class T>
bool equal(const vector<T>& a, const vector<T>& b) {
    return a.size() == b.size() && (a.empty() || !std::memcmp(a.data(), b.data(), a.size() * sizeof(T)));
}
void repeat(const Land& l) {
    auto other = terrain(l.seed, l.form);
    auto& a = l.route;
    auto& b = other.route;
    require(l.form == other.form && l.key == other.key && l.dip == other.dip && l.open == other.open && l.sea == other.sea,
            "different settings");
    require(equal(a.path, b.path) && equal(a.clearings, b.clearings) && equal(a.fords, b.fords) && a.loop == b.loop && a.high == b.high &&
                a.length == b.length && a.maxSlope == b.maxSlope && a.edge == b.edge,
            "different route");
    require(equal(l.course, other.course) && equal(l.sinks, other.sinks) && l.brooks.size() == other.brooks.size(), "different drainage");
    for (size_t i = 0; i < l.brooks.size(); ++i) {
        auto& p = l.brooks[i];
        auto& q = other.brooks[i];
        require(equal(p.bed, q.bed) && equal(p.half, q.half) && equal(p.line, q.line) && p.pool == q.pool && p.wet == q.wet,
                "different brook");
    }
    for (int i = 0; i < N * N; ++i) {
        auto& p = l.cells[i];
        auto& q = other.cells[i];
        require(!std::memcmp(&p, &q, offsetof(Cell, trunk) + sizeof(bool)), "different samples");
    }
}

void features(const Land& l, int wet, int rock, float peak) {
    auto& r = l.route;
    require(r.high >= 0 && r.high < int(r.path.size()) && r.edge >= 0 && r.edge < int(r.path.size()), "invalid viewpoint");
    require(len(r.path[0].x - r.clearings[0].centre.x, r.path[0].z - r.clearings[0].centre.z) < r.clearings[0].radius, "unlevel start");
    require(l.course.size() == N * N && l.sea == (l.form == 8), "missing survey");
    for (auto& f : r.fords) {
        require(f.at >= 0 && f.at < int(r.path.size()) && f.half > 0, "bad ford");
        auto p = r.path[f.at];
        require(l.cell(grid(p.x), grid(p.z)).bank <= 0, "dry ford");
    }
    for (int z = -500; z < 511; z += 47)
        for (int x = -491; x < 511; x += 53) {
            auto& c = l.cell(x, z);
            float d = 1e6f;
            for (auto& p : r.path) d = min(d, len(p.x - x, p.z - z));
            auto p = r.path[c.step];
            require(std::abs(len(p.x - x, p.z - z) - d) < .02f && std::abs(c.trail - d) < .02f, "wrong nearest path sample");
            d = 1e6f;
            for (auto& a : r.clearings) d = min(d, len(a.centre.x - x, a.centre.z - z) - a.radius);
            require(std::abs(d - c.opening) < .001f, "wrong nearest clearing");
        }
    for (auto& b : l.brooks) {
        require(b.bed.size() >= 4 && b.bed.size() == b.half.size() && b.line.size() > 20, "short brook");
        for (size_t j = 1; j < b.line.size(); ++j)
            require(b.line[j].along > b.line[j - 1].along && b.line[j].y >= b.line[j - 1].y && b.line[j].half > 0, "brook flows uphill");
    }
    auto [a, b] = std::minmax_element(r.path.begin(), r.path.end(), [](Point p, Point q) { return p.y < q.y; });
    switch (l.form) {
        case 0:
            require(r.fords.size() == 1 && l.brooks.size() >= 2 && peak > 65, "valley");
            break;
        case 1:
            require(wet >= 17000 && wet <= 86000 && !l.brooks.empty() && r.fords.empty(), "lake or inlet");
            break;
        case 2:
            require(peak >= 20 && peak <= 80 && rock == 0 && !wet && r.loop, "rolling relief");
            break;
        case 3:
            require(peak >= 110 && peak <= 160 && b->y - a->y > 35 && rock > 0, "missing summit or climb");
            break;
        case 4:
            require(r.path.front().y - a->y > 18 && r.path.back().y - a->y > 18 && rock > 0, "missing ramps");
            break;
        case 5:
            require(peak > 50 && rock > 0 && b->y - a->y > 10, "missing ridge or pass");
            break;
        case 6:
            require(wet >= 500 && wet < 9000 && b->y - a->y > 12, "missing bowls or tarn");
            break;
        case 7:
            require(peak < 32 && r.fords.size() >= 2 && wet >= 45000, "fen");
            break;
        case 8: {
            float near = Dry;
            for (auto& p : r.path) near = min(near, l.cell(grid(p.x), grid(p.z)).bank);
            bool sea = false;
            for (int x = -H; x < H; ++x)
                if (min({l.cell(x, 511).bank, l.cell(x, -512).bank, l.cell(511, x).bank, l.cell(-512, x).bank}) < 0) sea = true;
            require(sea && wet >= 150000 && rock > 0 && near < 62, "coast");
            break;
        }
    }
}
void checkShape(const Land& l, double ms) {
    auto& r = l.route;
    float steep = 0, relief = 0, shore = 100, turn = 0, flat = 0, edge = 1000, deep = 0;
    int wet = 0, rock = 0;
    vector<uint8_t> done(N * N);
    vector<int> fifo;
    fifo.reserve(N * N);
    auto add = [&](int i) {
        if (!done[i]) {
            done[i] = 1;
            fifo.push_back(i);
        }
    };
    for (int i : l.sinks) add(i);
    for (int z = -H; z < H; ++z)
        for (int x = -H; x < H; ++x) {
            int i = at(x, z);
            auto& c = l.cells[i];
            require(std::isfinite(c.y + c.water + c.slope + c.trail + c.opening + c.runoff + c.low + c.bar + c.brook + c.bank),
                    "nonfinite sample");
            require(c.step >= 0 && c.step < int(r.path.size()), "bad route index");
            if (c.bank <= 0) {
                add(i);
                ++wet;
                require(c.y <= c.water + .0063f, "dry hole");
                if (c.bank <= -1.5f) require(c.water - c.y >= .25f, "shallow water");
                for (int j : {1, N, N + 1, N - 1}) {
                    if (i + j >= N * N || std::abs(i % N - (i + j) % N) > 1) continue;
                    auto& q = l.cells[i + j];
                    if (q.bank <= 0) require(std::abs(q.water - c.water) < .03f * (j == N || j == 1 ? 1.f : 1.4143f), "water grade");
                }
            } else if (c.bank >= 1)
                shore = min(shore, c.y - c.water);
            int dist = max(std::abs(x), std::abs(z));
            if (dist <= 374) relief = max(relief, c.y - c.low);
            if (dist == 510 && (!l.sea || c.bank >= 30)) {
                float base = l.cell(std::clamp(x, -390, 390), std::clamp(z, -390, 390)).y;
                float inner = l.cell(std::clamp(x, -wall, wall), std::clamp(z, -wall, wall)).y;
                edge = min(edge, c.y - max(base, inner));
            }
            if (x > -H && z > -H && x < 511 && z < 511) {
                float g = .5f * len(l.cells[i + 1].y - l.cells[i - 1].y, l.cells[i + N].y - l.cells[i - N].y);
                steep = max(steep, g);
                if (g > 1) ++rock;
            }
        }
    for (size_t k = 0; k < fifo.size(); ++k) {
        int i = fifo[k], x = i % N, z = i / N;
        for (int a = max(z - 1, 0); a <= min(N - 1, z + 1); ++a)
            for (int b = max(x - 1, 0); b <= min(N - 1, x + 1); ++b) {
                int j = a * N + b;
                if (!done[j] && l.cells[j].y >= l.cells[i].y) add(j);
            }
    }
    require(fifo.size() == N * N, "enclosed depression");
    int n = int(r.path.size());
    float grade = 0;
    for (int i = 0; i < n; ++i) {
        auto p = r.path[i];
        require(max(std::abs(p.x), std::abs(p.z)) <= 346, "path outside");
        auto& c = l.cell(grid(p.x), grid(p.z));
        if (c.bank < 3.5f) {
            bool ford = false;
            for (auto f : r.fords)
                if (std::abs(i - f.at) <= f.half + 8) ford = true;
            require(ford, "path too close to water");
            deep = max(deep, c.water - p.y);
        }
        if (!i && !r.loop) continue;
        auto q = r.path[(i + n - 1) % n];
        float d = len(p.x - q.x, p.z - q.z);
        require(d >= .7f && d <= 1.5f, "station spacing");
        grade = max(grade, std::abs(p.y - q.y) / d);
        if (i + 1 < n || r.loop) {
            auto a = r.path[(i + 1) % n];
            float h = len(a.x - p.x, a.z - p.z);
            turn = max(turn, 2 * len((p.x - q.x) / d - (a.x - p.x) / h, (p.z - q.z) / d - (a.z - p.z) / h) / (d + h));
        }
    }
    for (auto& a : r.clearings) {
        require(a.radius >= 8 && a.radius <= 12, "clearing radius");
        for (int x = -12; x <= 12; ++x)
            for (int z = -12; z <= 12; ++z)
                if (len(float(x), float(z)) <= a.radius) flat = max(flat, std::abs(l.height(a.centre.x + x, a.centre.z + z) - a.centre.y));
    }
    std::printf(
        "%4.0fms h%.1f wet%d rock%d slope%.2f route%.0f grade%.3f turn%.3f pads%zu err%.3f fords%zu depth%.3f brooks%zu edge%.2f "
        "shore%.3f ",
        ms, relief, wet, rock, steep, r.length, grade, turn, r.clearings.size(), flat, r.fords.size(), deep, l.brooks.size(), edge, shore);
    require(shore >= .05f, "flooded shore");
    require(grade <= .25f, "path grade");
    require(r.length >= 500 && r.length <= 1200, "walk length");
    require(turn < .17f, "tight bend");
    require(deep <= .32f, "ford depth");
    require(flat <= .025f, "uneven clearing");
    require(r.clearings.size() >= 6 && r.clearings.size() <= 10, "clearing count");
    require(edge >= 14, "low border");
    require(steep <= 2.75f, "excessive slope");
    features(l, wet, rock, relief);
    require(ms < 1500, "slow terrain");
}

// Small labels keep the comparison sheet useful outside the build log.
void label(vector<uint8_t>& image, int width, int x, int y, const std::string& text) {
    static const char* const glyphs[] = {
        "0e11111f111111", "1e11111e11111e", "0f10101010100f", "1e11111111111e", "1f10101e10101f", "1f10101e101010",
        "0f10101711110f", "1111111f111111", "0e04040404040e", "0702020212120c", "11121418141211", "1010101010101f",
        "111b1515111111", "11191513111111", "0e11111111110e", "1e11111e101010", "0e11111115120d", "1e11111e141211",
        "0f10100e01011e", "1f040404040404", "1111111111110e", "11111111110a04", "1111111515150a", "11110a040a1111",
        "11110a04040404", "1f01020408101f", "0e11131519110e", "040c040404040e", "0e11010204081f", "1e01010e01011e",
        "02060a121f0202", "1f10101e01011e", "0e10101e11110e", "1f010204080808", "0e11110e11110e", "0e11110f01010e"};
    for (char c : text) {
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c != ' ') {
            auto font = glyphs[c >= 'A' ? c - 'A' : 26 + c - '0'];
            for (int j = 0; j < 7; ++j) {
                auto digit = [](char ch) { return ch <= '9' ? ch - '0' : ch - 'a' + 10; };
                int row = digit(font[2 * j]) * 16 + digit(font[2 * j + 1]);
                for (int k = 0; k < 5; ++k)
                    if (row & (16 >> k))
                        for (int v = 0; v < 2; ++v)
                            for (int u = 0; u < 2; ++u) {
                                auto p = image.data() + 3 * ((y + 2 * j + v) * width + x + 2 * k + u);
                                p[0] = 237;
                                p[1] = 235;
                                p[2] = 210;
                            }
            }
        }
        x += 12;
    }
}
void preview(Land& l) {
    Random r({l.seed}, mapgen::kStreamDress);
    l.colour.resize(N * N * 3);
    for (auto& m : l.masks) m.resize(N * N);
    for (int i = 0; i < N * N; ++i) {
        auto& c = l.cells[i];
        float x = float(i % N - H), z = float(511 - i / N);
        c.stone = smooth(.57f, 1.09f, c.slope);
        float brush = noise(x, z, 73, l.key + 41) + .44f * noise(x, z, 29, l.key + 54);
        c.forest = smooth(l.open - .65f, l.open - .08f, brush) * smooth(12, 48, c.trail) * smooth(2, 15, c.opening) *
                   smooth(3, 12, c.bank) * (1 - c.stone);
        float light = .95f + .16f * noise(x, z, 27, l.key + 20) - .23f * c.forest;
        float trail = smooth(2.6f, 1, c.trail);
        float sand = smooth(4, 0, c.bank);
        float dirt = max(trail, sand);
        l.colour[3 * i] = uint8_t(light * (112 + 51 * dirt + 22 * c.stone));
        l.colour[3 * i + 1] = uint8_t(light * (141 - 12 * dirt - 16 * c.stone));
        l.colour[3 * i + 2] = uint8_t(light * (63 + 26 * dirt + 56 * c.stone));
        l.masks[Grass][i] = uint8_t(131 * (1 - dirt) * (1 - c.stone));
        if (c.forest > .1f && roll(r) < .012f * c.forest) {
            float h = roll(r, 8, 21);
            l.objects.push_back({Tree, r.chance(25) ? 2 : 0, {x, c.y, z}, 1, .26f * h, h, 0, 1, roll(r, .82f, 1.14f), false});
        }
    }
}
}  // namespace
int run(int argc, char** argv) {
    bool sweep = argc > 1 && std::string(argv[1]) == "--sweep";
    if (sweep) {
        --argc;
        ++argv;
    }
    require(argc >= 4 && argc <= 5, "forms [--sweep] <folder> <first seed> <count> [form 1-9]");
    fs::path dir = argv[1];
    fs::create_directories(dir);
    uint64_t start = std::stoull(argv[2]);
    int count = std::stoi(argv[3]), first = argc == 5 ? std::stoi(argv[4]) - 1 : 0, last = argc == 5 ? first + 1 : Forms;
    require(first >= 0 && last <= Forms && count > 0 && uint64_t(count - 1) <= UINT64_MAX - start, "invalid range");
    constexpr int side = 378;
    int width = min(count, 3) * (side + 4), height = (last - first) * (side + 36);
    vector<uint8_t> sheet(width * height * 3, 22);
    int failed = 0;
    for (int f = first; f < last; ++f)
        for (int n = 0; n < count; ++n) {
            std::printf("%d %llu ", f + 1, start + n);
            auto begin = Clock::now();
            auto l = terrain(start + n, f);
            double ms = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
            try {
                checkShape(l, ms);
                if (!n) {
                    repeat(l);
                    std::printf("repeat identical ");
                }
                std::puts("OK");
            } catch (const std::exception& e) {
                ++failed;
                std::printf("FAIL %s\n", e.what());
            }
            if (n < 3 || !sweep) {
                preview(l);
                view(l, (dir / (std::to_string(f + 1) + "_" + std::to_string(start + n) + ".png")).u8string());
                if (n < 3) {
                    int x = n * (side + 4), y = (f - first) * (side + 36);
                    label(sheet, width, x + 4, y + 10, std::to_string(f + 1) + " " + forms[f]);
                    std::string seed = "SEED " + std::to_string(start + n);
                    if (seed.size() > 13) seed = std::to_string(start + n);
                    if (seed.size() <= 13) label(sheet, width, x + side - int(seed.size()) * 12 - 4, y + 10, seed);
                    overview(l, sheet.data() + 3 * ((y + 32) * width + x), width, side);
                }
            }
        }
    require(mapgen::write_png((dir / "contact.png").u8string(), width, height, 3, 8, sheet), "contact write");
    std::printf("%d maps, %d failed\n", (last - first) * count, failed);
    return failed ? 1 : 0;
}
}  // namespace land
int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    try {
        return land::run(argc, argv);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 2;
    }
}
