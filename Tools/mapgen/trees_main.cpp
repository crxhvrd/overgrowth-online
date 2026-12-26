// trees.exe <the game's folder, with Data> <out folder> <trees.json>   the joined trees, without the game
#include "../../Source/MapGen/tree_baker.h"
#include <chrono>
#include <cstdio>
int main(int n, char** a) {
    if (n < 4) return printf("trees.exe <game folder> <out folder> <trees.json>\n"), 1;
    const auto t = std::chrono::steady_clock::now(); std::string problem;
    const auto trees = mapgen::bake_trees(a[1], a[2], &problem);
    for (const auto& k : trees) { printf("%-16s %5.1f m, crown %4.1f, trunk %.2f:", k.name.c_str(), k.height, k.crown_radius, k.trunk_radius); for (const auto& p : k.parts) printf(" %s %d", p.file.c_str() + 21 + k.name.size() + 1, p.tris); printf("\n"); }
    printf("%d trees, %s%lld ms\n", (int)trees.size(), problem.empty() ? "" : (problem + ", ").c_str(), (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t).count());
    return trees.empty() || !mapgen::bake_plants(a[1], a[2], &problem) || !mapgen::bake_logs(a[1], a[2], &problem) || !mapgen::write_tree_list(trees, a[3]);
}
