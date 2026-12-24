#include "../../Source/MapGen/land.h"
#include "../../Source/MapGen/map_png.h"
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <math.h>
#include <fstream>
#include <stdexcept>

namespace land {
static void require(bool test, const char* message) {
    if (!test) throw std::runtime_error(message);
}
// Independently trace all non-increasing drainage paths back from the outlet.
// Flats (especially combat benches) are allowed only if they have a spill path.
static void outlets(const Land& l) {
    vector<uint8_t> seen(N * N);
    vector<int> queue;
    queue.reserve(N * N);
    for (int i = 0; i < N * N; ++i)
        if (l.cells[i].bank <= 0) {
            queue.push_back(i);
            seen[i] = 1;
        }
    for (int i : l.sinks)
        if (!seen[i]) {
            queue.push_back(i);
            seen[i] = 1;
        }
    for (size_t n = 0; n < queue.size(); ++n) {
        int i = queue[n], x = i % N, y = i / N;
        for (int b = max(0, y - 1); b <= min(1023, y + 1); ++b)
            for (int a = max(0, x - 1); a <= min(1023, x + 1); ++a) {
                int j = b * N + a;
                if (!seen[j] && l.cells[j].y - l.rough[j] >= l.cells[i].y - l.rough[i] - .0001f) {
                    queue.push_back(j);
                    seen[j] = 1;
                }
            }
    }
    require(queue.size() == N * N, "closed drainage basin");
}
namespace fs = std::filesystem;
static vector<char> bytes(const fs::path& f) {
    std::ifstream in(f, std::ios::binary | std::ios::ate);
    require(in && in.tellg() > 0, "missing or empty file");
    vector<char> v(size_t(in.tellg()));
    in.seekg(0);
    in.read(v.data(), v.size());
    require(bool(in), "read error");
    return v;
}

// Compare the emitted files, including PNG headers and text formatting. Only ever remove
// a newly created private scratch directory. Keep failing cases for inspection.
static void verify(const Land& l) {
    outlets(l);
    auto temp = fs::temp_directory_path() / ("landgen-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    require(fs::create_directory(temp), "cannot create scratch folder");
    auto a = temp / "a", b = temp / "b";
    output(l, a.u8string());
    Land again = terrain(l.seed, l.form);
    again.baked = l.baked;
    again.structures = l.structures;
    populate(again);
    check(again);
    output(again, b.u8string(), true);
    int files = 0;
    for (auto& e : fs::recursive_directory_iterator(a))
        if (e.is_regular_file()) {
            require(bytes(e.path()) == bytes(b / e.path().lexically_relative(a)), "different files on second generation");
            ++files;
        }
    require(files >= Layers + 6 + 2 * int(l.brooks.size()), "incomplete output");
    fs::remove_all(temp);
}
static uint64_t number(const char* s) {
    uint64_t v = 0;
    const char* last = s + std::char_traits<char>::length(s);
    auto result = std::from_chars(s, last, v);
    require(result.ec == std::errc{} && result.ptr == last, "expected unsigned decimal integer");
    return v;
}
int run(int argc, char** argv) {
    bool baked = argc > 1 && std::string(argv[1]) == "--baked";
    if (baked) {
        --argc;
        ++argv;
    }
    int form = -1;  // (--form n: all of one form; --forms: each seed's is seed % Forms)
    if (argc > 2 && std::string(argv[1]) == "--form") {
        form = int(number(argv[2])) % Forms;
        argc -= 2;
        argv += 2;
    }
    bool structures = argc > 1 && std::string(argv[1]) == "--structures";  // (with what somebody built)
    if (structures) {
        --argc;
        ++argv;
    }
    std::string arg = argc > 1 ? argv[1] : "";
    bool sweep = arg == "--check", preview = arg == "--view";
    require((sweep && argc <= 4) || (!sweep && argc == 4 && !arg.empty() && (preview || arg[0] != '-')),
            "Usage: landgen [--baked] [--form n] [--structures] <folder> <seed> <count> | --view <seed> <out.png> | --check [first [count]]");
    uint64_t seed = argc > 2 ? number(argv[2]) : 0, count = preview ? 1 : argc > 3 ? number(argv[3])
                                                                                   : 40;
    require(count && count - 1 <= UINT64_MAX - seed, "invalid seed range");
    std::printf("%s\n", baked ? "Baked forest (requires Data/Objects/Forest and draw ranges)" : "Stock game trees");
    for (uint64_t i = 0; i < count; ++i) {
        auto start = std::chrono::steady_clock::now();
        Land l = terrain(seed + i, form);
        l.baked = baked;
        l.structures = structures;
        populate(l);
        int blown = 0;
        for (auto& c : l.cells) blown += c.drift > .4f;
        std::printf("  sand %.2f on its shores, %.2f blown: %d m2\n", l.sand, l.blown, blown);
        if (std::getenv("LAND_STATS")) {  // (how well the thinned ground follows the planned one where one walks)
            double sum = 0, n = 0, rough = 0, steep = 0;
            float most = 0;
            for (int z = -end; z < end; ++z)
                for (int x = -end; x < end; ++x) {
                    if (l.cell(x, z).slope > .6f || l.cell(x, z).bank < 3) continue;
                    const float off = l.ground(float(x), float(z)) - l.cell(x, z).y;
                    sum += off * off, ++n, rough += sq(l.rough[at(x, z)]), most = max(most, std::abs(off));
                    steep += len(l.rough[at(x + 1, z)] - l.rough[at(x - 1, z)], l.rough[at(x, z + 1)] - l.rough[at(x, z - 1)]) > .6f;
                }
            int inside = 0;
            for (size_t f = 0; f < l.meshFaces.size(); f += 3) inside += max(std::abs(l.meshVerts[l.meshFaces[f] * 3]), std::abs(l.meshVerts[l.meshFaces[f] * 3 + 2])) < end;
            std::printf("  ground: %zu triangles, %d where one walks; off by %.1f cm (most %.0f), roughness %.1f cm, %.2f%% of it steep\n", l.meshFaces.size() / 3, inside, 100 * std::sqrt(sum / n), 100 * most, 100 * std::sqrt(rough / n), 100 * steep / n);
        }
        try {
            check(l);
        } catch (const std::exception& e) {
            if (!preview) throw;  // (a picture of what is wrong helps)
            std::printf("  NOT GOOD: %s\n", e.what());
        }
        if (preview)
            view(l, argv[3]);
        else if (sweep)
            verify(l);
        else
            mapgen::written(), output(l, arg), std::printf("  fingerprint %016llx\n", (unsigned long long)mapgen::written());
        std::printf("  %.3fs %s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(), sweep ? "identical" : "OK");
        std::fflush(stdout);
    }
    return 0;
}
}  // namespace land

int main(int argc, char** argv) {
    if (std::getenv("MAPGEN_NO_FMA")) _set_FMA3_enable(0);  // (as another PC would calculate: the fingerprint must not change)
    try {
        return land::run(argc, argv);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "landgen: %s\n", e.what());
        return 1;
    }
}
