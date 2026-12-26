#include "generated_arena.h"
#include "land.h"
#include "map_png.h"
#include "mapgen.h"
#include "tree_baker.h"

#include <Internal/filesystem.h>
#include <Internal/modid.h>
#include <Logging/logdata.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <stdexcept>

static const char* kFolders[] = {"Data/Levels/_gen", "Data/Textures/Terrain/_gen", "Data/LevelNavmeshes/_gen", "Data/LevelInfo/_gen", "Data/Objects/_gen", "Data/Models/_gen"};

bool IsGeneratedMapPath(const std::string& path) {
    return path.find("Data/Textures/Terrain/_gen/") == 0 || path.find("Data/Levels/_gen/") == 0 || path.find("Data/Objects/Forest/") == 0 || path.find("Data/Objects/_gen/") == 0;
}

// The last map made here: its path, and how another PC makes it (kind, seed, fighters, sides, duel or the landscape's form, fingerprint)
static std::string made_path, made_recipe;

void DeleteGeneratedArenas() {
    made_path.clear();
    made_recipe.clear();
    const std::string write = GetWritePath(CoreGameModID);
    if (write.empty()) {
        return;
    }
    for (const char* folder : kFolders) {
        std::error_code e;
        std::filesystem::remove_all(std::filesystem::u8path(write + folder), e);
        if (e) {
            LOGW << "Generated arena: could not delete " << folder << ": " << e.message() << std::endl;
        }
    }
}

// The far trees' pictures (card_baker.h): once the game has its own compressed copy of one, whole, the picture itself (8 MB each, 27 of them)
// goes. False: one is there in neither form
static bool SlimCards(const std::string& folder) {
    std::error_code e;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(std::filesystem::u8path(folder), e)) {
        const std::string name = entry.path().filename().u8string();
        if (name.size() < 9 || name.compare(name.size() - 9, 9, "_card.obj") != 0) {
            continue;
        }
        for (const char* kind : {"_c.tga", "_n.tga", "_d.tga"}) {
            const std::string picture = folder + "/" + name.substr(0, name.size() - 4) + kind;
            std::error_code no_picture, no_copy;
            const uintmax_t size = std::filesystem::file_size(std::filesystem::u8path(picture), no_picture);
            const uintmax_t copy = std::filesystem::file_size(std::filesystem::u8path(picture + "_converted.dds"), no_copy);
            if (no_picture && no_copy) {
                return false;
            }
            if (!no_picture && !no_copy && copy * 3 >= size) {  // (DXT5 with its smaller levels: a third)
                std::filesystem::remove(std::filesystem::u8path(picture), no_picture);
            }
        }
    }
    return !e;
}

std::string EnsureForestTrees() {
    static const char* kVersion = "13";  // (change it with tree_baker.cpp or plant_baker.cpp: players' trees are then made again)
    const std::string write = GetWritePath(CoreGameModID), list = write + "Data/Objects/Forest/trees.json", stamp = write + "Data/Objects/Forest/version.txt";
    std::string have;
    std::ifstream(std::filesystem::u8path(stamp)) >> have;
    std::error_code e;
    if (have == kVersion && std::filesystem::exists(std::filesystem::u8path(list), e) && SlimCards(write + "Data/Models/Forest")) {
        return list;
    }
    const std::string one = "Data/Objects/Plants/Trees/prefabs/elm_small.xml";
    char found[kPathSize];
    if (FindFilePath(one.c_str(), found, kPathSize, kDataPaths, false) == -1) {
        LOGE << "Forest trees: the game's trees were not found" << std::endl;
        return "";
    }
    const auto start = std::chrono::steady_clock::now();
    const std::string game = std::string(found).substr(0, strlen(found) - one.size());
    std::filesystem::remove_all(std::filesystem::u8path(write + "Data/Objects/Forest"), e);
    std::filesystem::remove_all(std::filesystem::u8path(write + "Data/Models/Forest"), e);  // (with the engine's caches of the old ones)
    std::string problem;
    const std::vector<mapgen::Tree> trees = mapgen::bake_trees(game, write, &problem);
    // (the levels stand each part by land_trees.cpp's middles: by an older bake's, a tree's far versions were 3 m off its near one)
    for (int i = 0; i < land::TreeSpecies; ++i) {
        for (const land::Part& p : land::trees[i].parts) {
            for (const mapgen::Tree& tree : trees) {
                for (const mapgen::TreePart& q : tree.parts) {
                    const double off = std::max(std::fabs(p.centre.x - q.centre[0]), std::max(std::fabs(p.centre.y - q.centre[1]), std::fabs(p.centre.z - q.centre[2])));
                    if (q.file == p.file && off > 0.01) {
                        LOGE << "Forest trees: " << q.file << " is " << off << " m off land_trees.cpp's place for it" << std::endl;
                    }
                }
            }
        }
    }
    // (flowers: the game's one wildflower under three more names, recoloured as it is drawn, DetailObjectSurface::Draw)
    char flower[kPathSize];
    if (FindFilePath("Data/Objects/Plants/Groundcover/wildflowers/blue_wildflower.xml", flower, kPathSize, kDataPaths, false) != -1) {
        for (const char* colour : {"yellow", "white", "pink"}) {
            std::filesystem::copy_file(std::filesystem::u8path(flower), std::filesystem::u8path(write + "Data/Objects/Forest/flower_" + colour + ".xml"), std::filesystem::copy_options::overwrite_existing, e);
        }
    }
    if (trees.empty() || !mapgen::bake_plants(game, write, &problem) || !mapgen::bake_logs(game, write, &problem) || !mapgen::write_tree_list(trees, list)) {
        LOGE << "Forest trees: " << (problem.empty() ? "could not write them" : problem) << std::endl;
        return "";
    }
    std::ofstream(std::filesystem::u8path(stamp)) << kVersion;
    LOGI << "Forest trees: " << trees.size() << " made in " << std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count() << " ms" << std::endl;
    return list;
}

static std::string Made(const std::string& path, const std::string& recipe) {
    made_path = path;
    made_recipe = recipe + " " + std::to_string(mapgen::written());
    ClearFileLookups();  // (files that weren't there a moment ago)
    return path;
}

// An arena from settled settings, its files written; "" when they aren't good
static std::string WriteArena(const mapgen::Settings& s, mapgen::Layout* layout, mapgen::Report* report) {
    const auto start = std::chrono::steady_clock::now();
    const std::string write = GetWritePath(CoreGameModID);
    *layout = mapgen::make_checked(s, report);
    char name[32];
    snprintf(name, sizeof(name), "a_%016llx", (unsigned long long)layout->settings.seed);  // (a name never used before: the engine remembers files by it)
    mapgen::written();
    if (!report->ok || !mapgen::write_terrain(*layout, write, name) || !mapgen::write_level(*layout, write, name, "Generated arena")) {
        LOGE << "Generated arena: " << (report->ok ? "could not write its files" : "no map passed the checks") << std::endl;
        DeleteGeneratedArenas();
        return "";
    }
    LOGI << "Generated arena: seed " << s.seed << " try " << layout->settings.attempt + 1 << ", " << layout->shape << ", for " << s.fighters << (s.duel ? " duel" : "") << ", " << s.sides
         << " sides, score " << report->score << ", " << std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count() << " ms" << std::endl;
    return Made(std::string("Data/Levels/_gen/") + name + ".xml", "arena " + std::to_string(s.seed) + " " + std::to_string(s.fighters) + " " + std::to_string(s.sides) + " " + (s.duel ? "1" : "0"));
}

std::string MakeGeneratedArena(int fighters, int sides, bool duel) {
    DeleteGeneratedArenas();
    if (EnsureForestTrees().empty()) {  // (the forest round the field)
        return "";
    }
    std::random_device device;
    mapgen::Settings s;
    s.seed = ((uint64_t)device() << 32 | device()) ^ (uint64_t)std::chrono::system_clock::now().time_since_epoch().count();
    s.fighters = std::max(2, std::min(8, fighters));
    s.sides = duel || sides < 2 ? 0 : std::min(4, sides);
    s.duel = duel;
    mapgen::Report report;
    mapgen::Layout layout;
    static std::string last_shape;  // (not the same kind twice in a row)
    mapgen::Settings chosen = s;
    bool found = false;
    for (int i = 0; i < 12 && (!found || layout.shape == last_shape); ++i, ++s.seed) {
        mapgen::Report r;
        mapgen::Layout l = mapgen::make_checked(s, &r);
        if (r.ok) {
            layout = l;
            chosen = s;
            found = true;
        }
    }
    last_shape = layout.shape;
    return WriteArena(chosen, &layout, &report);
}

// One landscape, its files written; throws what is wrong with it
static std::string WriteLandscape(uint64_t seed, int form) {
    const auto start = std::chrono::steady_clock::now();
    auto ms = [&] { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count(); };
    land::Land l = land::terrain(seed, form);
    l.baked = true;
    const auto shaped = ms();
    land::populate(l);
    const auto planted = ms();
    land::check(l, false);
    mapgen::written();
    land::output(l, GetWritePath(CoreGameModID), true);
    LOGI << "Generated landscape: shaped at " << shaped << ", planted at " << planted << " ms" << std::endl;
    LOGI << "Generated landscape: seed " << seed << ", " << land::forms[l.form] << " (" << l.look.wood << ", " << l.look.hour << "), " << l.objects.size() << " things, " << ms() << " ms" << std::endl;
    return Made("Data/Levels/_gen/l_" + std::to_string(seed) + ".xml", "land " + std::to_string(seed) + " " + std::to_string(form) + " 0 0");
}

std::string MakeGeneratedLandscape() {
    DeleteGeneratedArenas();
    if (EnsureForestTrees().empty()) {
        return "";
    }
    std::random_device device;
    static std::vector<int> deck;  // the forms still to come, shuffled: each is seen once before any comes again
    static int last = -1;
    for (int i = 0; i < 6; ++i) {
        if (deck.empty()) {
            for (int k = 0; k < land::Forms; ++k) deck.push_back(k);
            for (int k = land::Forms - 1; k > 0; --k) std::swap(deck[k], deck[device() % (k + 1)]);
            if (deck.back() == last) std::swap(deck.front(), deck.back());
        }
        const uint64_t seed = device();
        const int form = deck.back();
        deck.pop_back();
        try {
            const std::string path = WriteLandscape(seed, form);
            last = form;
            return path;
        } catch (const std::exception& e) {
            LOGW << "Generated landscape: seed " << seed << " was no good: " << e.what() << std::endl;
        }
    }
    DeleteGeneratedArenas();
    return "";
}

std::string GeneratedMapRecipe(const std::string& path) { return !path.empty() && path == made_path ? made_recipe : std::string(); }

std::string MakeGeneratedMap(const std::string& recipe, bool* same) {
    *same = false;
    std::istringstream in(recipe);
    std::string kind;
    uint64_t seed = 0, fingerprint = 0;
    int a = 0, b = 0, c = 0;
    if (!(in >> kind >> seed >> a >> b >> c >> fingerprint) || (kind != "arena" && kind != "land")) {
        LOGE << "Generated map: not a recipe: " << recipe << std::endl;
        return "";
    }
    if (recipe == made_recipe) {  // (told twice: it lies there)
        *same = true;
        return made_path;
    }
    DeleteGeneratedArenas();
    if (EnsureForestTrees().empty()) {
        return "";
    }
    std::string path;
    if (kind == "arena") {
        mapgen::Settings s;
        s.seed = seed;
        s.fighters = std::max(2, std::min(8, a));
        s.sides = std::max(0, std::min(4, b));
        s.duel = c != 0;
        mapgen::Layout layout;
        mapgen::Report report;
        path = WriteArena(s, &layout, &report);
    } else if (a >= 0 && a < land::Forms) {
        try {
            path = WriteLandscape(seed, a);
        } catch (const std::exception& e) {
            LOGE << "Generated map: seed " << seed << " doesn't come out here: " << e.what() << std::endl;
        }
    }
    *same = !path.empty() && made_recipe == recipe;
    LOGI << "Generated map: the host's " << kind << " made here, " << (*same ? "the same to the last byte" : "but NOT the same") << std::endl;
    return path;
}

static const char* const kPacked[] = {"Data/Levels/_gen/", "Data/Textures/Terrain/_gen/", "Data/Models/_gen/", "Data/Objects/_gen/"};

std::string PackGeneratedMap(const std::string& path) {
    std::string out;
    if (path.empty() || path != made_path) return out;
    const std::string stem = std::filesystem::u8path(path).stem().u8string(), write = GetWritePath(CoreGameModID);
    auto number = [&](uint32_t v) { out.append(reinterpret_cast<const char*>(&v), 4); };
    for (uint32_t folder = 0; folder < 4; ++folder) {
        std::error_code e;
        for (auto& entry : std::filesystem::directory_iterator(std::filesystem::u8path(write + kPacked[folder]), e)) {
            const std::string name = entry.path().filename().u8string();
            // (not what this PC's game has made of them since)
            if (name.compare(0, stem.size(), stem) != 0 || name.find("cache") != std::string::npos || name.find("_normal.png") != std::string::npos || name.find("_baked") != std::string::npos) continue;
            std::ifstream in(entry.path(), std::ios::binary);
            std::ostringstream data;
            data << in.rdbuf();
            number(folder);
            number((uint32_t)name.size());
            out += name;
            number((uint32_t)data.str().size());
            out += data.str();
        }
    }
    return out;
}

bool UnpackGeneratedMap(const std::string& path, const std::string& files) {
    DeleteGeneratedArenas();
    if (EnsureForestTrees().empty()) return false;
    const std::string stem = std::filesystem::u8path(path).stem().u8string(), write = GetWritePath(CoreGameModID);
    size_t at = 0;
    int written = 0;
    auto number = [&](uint32_t* v) {
        if (files.size() - at < 4) return false;
        std::memcpy(v, files.data() + at, 4);
        at += 4;
        return true;
    };
    while (at < files.size()) {
        uint32_t folder, length, size;
        if (!number(&folder) || folder > 3 || !number(&length) || length > 120 || files.size() - at < length) return false;
        const std::string name = files.substr(at, length);
        at += length;
        // (a plain name of this map's own: nothing from outside chooses where it goes)
        if (stem.size() < 3 || name.compare(0, stem.size(), stem) != 0 || name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_.") != std::string::npos || name.find("..") != std::string::npos) return false;
        if (!number(&size) || files.size() - at < size) return false;
        if (!mapgen::write_file(write + kPacked[folder] + name, files.substr(at, size))) return false;
        at += size;
        ++written;
    }
    made_path.clear();
    made_recipe.clear();
    ClearFileLookups();
    LOGI << "Generated map: " << written << " files of the host's unpacked" << std::endl;
    return written > 0;
}
