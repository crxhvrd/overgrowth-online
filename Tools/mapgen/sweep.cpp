#include "../../Source/MapGen/mapgen.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <string_view>

namespace {
using namespace mapgen;

template <typename T>
bool parse(std::string_view arg, T& n) {
    auto end = arg.data() + arg.size();
    auto result = std::from_chars(arg.data(), end, n);
    return result.ec == std::errc() && result.ptr == end;
}

int usage() {
    std::cerr << "sweep [--same] first last [fighters sides duel]\n"
                 "sweep [--same] --plan seed file.bmp [fighters sides duel]\n"
                 "fighters 2-8, sides 0 or 2-4, duel 0 or 1\n";
    return 2;
}

// 24-bit bottom-up BMP, +x right, +z up. One grid square is 10 pixels.
// Dark green through sand shows elevation, pale dirt shows paths, chalk
// shows pads, gold ramps, rust ledges. Blue gates and orange duel pair.
bool plan(const Layout& l, const std::string& file) {
    int half = (l.radius / 100 + 2) * 10, width = 2 * half;
    int stride = 3 * width;  // width always a multiple of four
    std::vector<uint8_t> bmp(54 + stride * width);
    auto put = [&](int offset, int value) {
        for (int j = 0; j < 4; ++j) bmp[offset + j] = uint8_t(value >> (8 * j));
    };
    bmp[0] = 'B';
    bmp[1] = 'M';
    put(2, int(bmp.size()));
    put(10, 54);
    put(14, 40);
    put(18, width);
    put(22, width);
    put(26, 1 | (24 << 16));
    put(34, stride * width);
    auto pixel = [&](int x, int z, int colour) {
        if (x < -half || x >= half || z < -half || z >= half) return;
        int offset = 54 + (z + half) * stride + (x + half) * 3;
        for (int j = 0; j < 3; ++j) bmp[offset + j] = uint8_t(colour >> (8 * j));
    };
    for (int z = -half; z < half; ++z) {
        for (int x = -half; x < half; ++x) {
            int i = at((x + 5 + 10 * kHalf) / 10 - kHalf, (z + 5 + 10 * kHalf) / 10 - kHalf);
            int h = l.height[i];
            int colour = 0x547b67 + (h * 44 / 150) * 65536 + (h * 23 / 150) * 256;
            switch (l.ground[i]) {
                case kOutside: colour = 0x17232c; break;
                case kPath: colour += 0x202025; break;
                case kPad: colour += 0x263545; break;
                case kLedge: colour = 0x823e28 + (h * 25 / 150) * 0x010100; break;
                case kRamp: colour = 0xc68834 + (h * 18 / 150) * 0x010100; break;
            }
            pixel(x, z, colour);
        }
    }
    for (const Solid& b : l.solids) {
        int w = (b.yaw_deg % 180 ? b.half_d : b.half_w) / 10;
        int d = (b.yaw_deg % 180 ? b.half_w : b.half_d) / 10;
        int fill = b.kind == Solid::kWall ? 0x302b36 : b.kind == Solid::kRock ? 0x485365 : 0xb6ab99;
        for (int z = -d; z <= d; ++z)
            for (int x = -w; x <= w; ++x)
                pixel(b.x / 10 + x, b.z / 10 + z, std::abs(x) == w || std::abs(z) == d ? 0x151c27 : fill);
    }
    auto mark = [&](int x, int z, int colour) {
        for (int dx = -10; dx <= 10; ++dx) {
            for (int dz = -10; dz <= 10; ++dz) {
                int r = dx * dx + dz * dz;
                if (r <= 100) pixel(x / 10 + dx, z / 10 + dz, r > 64 ? 0x182330 : r > 36 ? 0xffffff : colour);
            }
        }
    };
    for (Start p : l.starts) mark(p.x, p.z, 0x008cff);
    for (Start p : l.duel) mark(p.x, p.z, 0xff6610);
    mark(l.centre_x, l.centre_z, 0xffe33a);
    std::ofstream output(file, std::ios::binary);
    output.write(reinterpret_cast<const char*>(bmp.data()), bmp.size());
    output.close();
    return bool(output);
}

struct Totals {
    uint64_t maps = 0, accepted = 0, attempts = 0, points = 0;
    void add(const Layout& l, const Report& report) {
        ++maps;
        accepted += report.ok;
        attempts += report.ok ? l.settings.attempt + 1 : 8;
        points += report.score;
    }
    void print(const std::string& name) const {
        std::cout << name << " accepted " << accepted << "/" << maps << " (" << 100.0 * accepted / maps
                  << "%), attempts " << attempts << ", mean score " << double(points) / maps << "\n";
    }
};
}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string_view> args;
    bool same = false, draw = false;
    for (int i = 1; i < argc; ++i) {
        std::string_view arg(argv[i]);
        if (arg == "--same") same = true;
        else if (arg == "--plan") draw = true;
        else args.push_back(arg);
    }
    Settings s;
    uint64_t last;
    int duel = 0;
    if (args.size() < 2 || args.size() > 5 || !parse(args[0], s.seed)) return usage();
    if (draw) last = s.seed;
    else if (!parse(args[1], last) || last < s.seed) return usage();
    if (args.size() == 5 && args[4] == "duel") args[4] = "1";
    if ((args.size() > 2 && !parse(args[2], s.fighters)) || s.fighters < 2 || s.fighters > 8 ||
        (args.size() > 3 && !parse(args[3], s.sides)) || s.sides < 0 || s.sides == 1 || s.sides > 4 ||
        (args.size() > 4 && !parse(args[4], duel)) || duel < 0 || duel > 1) return usage();
    s.duel = duel != 0;

    auto start = std::chrono::steady_clock::now();
    std::map<std::string, Totals> byShape;
    Totals all;
    uint64_t mismatches = 0;
    for (;; ++s.seed) {
        Report report;
        Layout l = make_checked(s, &report);
        all.add(l, report);
        byShape[l.shape].add(l, report);
        std::cout << s.seed << (report.ok ? " ok" : " rejected") << " attempts "
                  << (report.ok ? l.settings.attempt + 1 : 8) << " score " << report.score << " " << l.shape;
        if (!report.ok) std::cout << " best attempt " << l.settings.attempt + 1;
        for (const auto& p : report.problems) std::cout << " | " << p;
        if (same) {
            Report again;
            Layout second = make_checked(s, &again);
            if (digest(l) != digest(second) || l.shape != second.shape || report.ok != again.ok ||
                report.score != again.score || report.problems != again.problems) {
                ++mismatches;
                std::cout << " | Repeat differs";
            }
        }
        std::cout << "\n";
        if (draw && !plan(l, std::string(args[1]))) {
            std::cerr << "Could not write " << args[1] << "\n";
            return 2;
        }
        if (s.seed == last) break;
    }
    double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::cout << std::fixed << std::setprecision(2);
    for (const auto& entry : byShape) entry.second.print(entry.first);
    all.print("Total");
    if (same) std::cout << "Repeat mismatches " << mismatches << "\n";
    std::cout << seconds << " s, " << seconds * 1000 / all.maps << " ms/seed\n";
    return all.accepted != all.maps || mismatches ? 1 : 0;
}
