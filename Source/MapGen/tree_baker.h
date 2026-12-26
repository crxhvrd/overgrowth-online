// Overgrowth Online: the game's trees for whole forests. Its tree prefabs are 6 to 51 objects each, drawn whole at
// any distance; here each becomes a trunk, leaves, leaves with fewer and larger clusters for the middle distance, and
// a far tree of about a hundred triangles. Made on the player's PC from the game's own files, once (docs_mapgen_plan.md).
#pragma once
#include <string>
#include <vector>

namespace mapgen {

struct TreePart {
    std::string file;       // the object, "Data/Objects/Forest/..."
    double centre[3];       // of its box, from the foot of the trunk, metres at scale 1 (objects stand by their box's centre)
    double tint[3];         // the prefab's colour for it: the object's color_r/g/b
    int near_m, far_m;      // drawn between these distances; far 0: no limit
    int tris;
};
struct Tree {
    std::string name;
    double height, crown_radius, trunk_radius;
    std::vector<TreePart> parts;  // trunk, leaves, leaves_mid, far; and far_only, which stands alone
};

// Reads the game's files under `game` ("<game>/Data/..."), writes under `out` ("<out>/Data/Objects/Forest", ".../Models/Forest").
// Empty when a file was missing; `problem` says which.
std::vector<Tree> bake_trees(const std::string& game, const std::string& out, std::string* problem);
// Patches of the game's grasses and fallen leaves, into the same folders (plant_baker.cpp)
bool bake_plants(const std::string& game, const std::string& out, std::string* problem);
// The game's fallen logs, stumps, roots and branches in our bark (bark.h), into the same folders
bool bake_logs(const std::string& game, const std::string& out, std::string* problem);
bool write_tree_list(const std::vector<Tree>& trees, const std::string& path);  // trees.json

}  // namespace mapgen
