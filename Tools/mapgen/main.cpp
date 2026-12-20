// mapgen.exe <folder> <first seed> <how many> [fighters 8] [sides 0] [duel]
// mapgen.exe <folder> <seed,seed,...> list [fighters 8] ...   these seeds as g_1, g_2, ... (the camp's test list)
// Makes the maps' files under <folder>/Data (a mod's folder, or the game's write folder); prints each map's shape and score.
#include "../../Source/MapGen/mapgen.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <math.h>
#include "../../Source/MapGen/map_png.h"

int main(int n, char** a) {
    if (getenv("MAPGEN_NO_FMA")) _set_FMA3_enable(0);  // (as another PC would calculate: the fingerprint must not change)
    if (n < 4) { puts("mapgen <folder> <first seed> <how many> [fighters] [sides] [duel]"); return 1; }
    mapgen::Settings s;
    s.fighters = n > 4 ? atoi(a[4]) : 8;
    s.sides = n > 5 ? atoi(a[5]) : 0;
    s.duel = n > 6 && !strcmp(a[6], "duel");
    int bad = 0;
    const bool list = !strcmp(a[3], "list");
    const char* at = a[2];
    for (int i = 0; list ? *at != 0 : i < atoi(a[3]); ++i) {
        if (list) {
            char* end = nullptr;
            s.seed = strtoull(at, &end, 10);
            if (end == at) break;
            at = *end == ',' ? end + 1 : end;
        } else {
            s.seed = strtoull(a[2], nullptr, 10) + (uint64_t)i;
        }
        mapgen::Report r;
        mapgen::Layout l = mapgen::make_checked(s, &r);
        const std::string name = "g_" + std::to_string(list ? (uint64_t)i + 1 : s.seed);
        mapgen::written();
        const bool written = mapgen::write_terrain(l, a[1], name) && mapgen::write_level(l, a[1], name, "Generated " + std::to_string(s.seed));
        printf("%s  %-14s try %d  score %3d  %s  %zu solids  %zu starts  %016llx%s\n", name.c_str(), l.shape.c_str(), l.settings.attempt + 1, r.score, r.ok ? "ok" : "NOT OK", l.solids.size(), l.starts.size(),
               (unsigned long long)mapgen::digest(l), written ? "" : "  COULD NOT WRITE");
        printf("  fingerprint %016llx\n", (unsigned long long)mapgen::written());
        for (const std::string& p : r.problems) printf("      %s\n", p.c_str());
        bad += !written || !r.ok;
    }
    return bad ? 2 : 0;
}
