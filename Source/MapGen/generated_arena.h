// Overgrowth Online: the arena made anew for every match (docs_mapgen_plan.md). Its files lie in the
// write folder only as long as they are played: the next one, and the game's start, delete them
#pragma once
#include <string>

// A new map from a random seed; the level's path to load, "" if it couldn't be made
std::string MakeGeneratedArena(int fighters, int sides, bool duel);
// A whole landscape to walk through (land.h), the same way
std::string MakeGeneratedLandscape();
// Online: what the last map was made from and the fingerprint of its files, "" when `path` isn't that map. Another PC makes
// the same from it: its path, and whether it came out the same to the last byte
std::string GeneratedMapRecipe(const std::string& path);
std::string MakeGeneratedMap(const std::string& recipe, bool* same);
// And the map's files in one piece, for a PC where it came out otherwise
std::string PackGeneratedMap(const std::string& path);
bool UnpackGeneratedMap(const std::string& path, const std::string& files);
void DeleteGeneratedArenas();
// A path of such a map's files (they lie in the write folder, where terrain isn't looked for otherwise)
bool IsGeneratedMapPath(const std::string& path);
// The joined trees (tree_baker.h) in the write folder, made when they aren't there yet or are an older version's.
// trees.json's path, "" if it failed
std::string EnsureForestTrees();
