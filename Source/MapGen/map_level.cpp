// The level file: terrain, sky, the solids as rocks and stone blocks, an invisible wall round it all,
// the starts as the arena's markers. Objects stand at the middle of their box (the engine centres models).
#include "field.h"
#include "map_png.h"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>

namespace mapgen {

static std::string fmt(const char* f, ...) {
    char b[1024]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    return b;
}
static std::string number(double v) { std::string s = fmt("%.4f", v); for (char& c : s) if (c == ',') c = '.'; return s; }

static std::string place(const char* tag, const std::string& file, double x, double y, double z, double sx, double sy, double sz, double yaw, int id, const std::string& inner, const std::string& more = "") {
    const double h = yaw * 3.14159265358979323846 / 360;
    return std::string("    <") + tag + " t0=\"" + number(x) + "\" t1=\"" + number(y) + "\" t2=\"" + number(z) + "\" s0=\"" + number(sx) + "\" s1=\"" + number(sy) + "\" s2=\"" + number(sz) +
           "\" q0=\"0\" q1=\"" + number(steady::sin(h)) + "\" q2=\"0\" q3=\"" + number(steady::cos(h)) + "\" euler_x=\"0\" euler_y=\"" + number(yaw * 3.14159265358979323846 / 180) + "\" euler_z=\"0\" id=\"" + fmt("%d", id) + "\"" +
           more + (file.empty() ? "" : " type_file=\"" + file + "\"") + ">\n        <parameters>" + inner + "</parameters>\n    </" + tag + ">\n";
}

struct Rock { const char* file; double w, h, d; };  // the box round the model, metres
static const Rock kRocks[] = {
    {"Data/Objects/Environment/Rocks/plain_rock_large.xml", 7.40, 4.79, 9.95}, {"Data/Objects/Environment/Rocks/plain_rock_small.xml", 3.53, 3.55, 4.45},
    {"Data/Objects/Environment/Cliffs/CliffRock_01.xml", 3.14, 4.83, 3.20},    {"Data/Objects/Environment/Cliffs/CliffRock_02.xml", 6.16, 3.52, 6.21},
    {"Data/Objects/Environment/Cliffs/CliffRock_03.xml", 3.63, 3.49, 3.75},    {"Data/Objects/Environment/Cliffs/CliffRock_04.xml", 2.48, 2.29, 2.52}};

bool write_level(const Layout& l, const std::string& folder, const std::string& name, const std::string& title) {
    if (l.field) return write_field(l, folder, name, title);
    Random dress(l.settings, kStreamDress);
    std::string o;
    int id = 1;
    o += place("CameraObject", "", 0, l.centre_y / 100.0 + 22, -l.radius / 100.0 * 0.8, 1, 1, 1, 180, id++, "");
    o += place("NavmeshRegionObject", "", 0, 8, 0, 2 * kHalf, 60, 2 * kHalf, 0, id++, "");
    // (the duel's two among them: the ladder takes a level pair about 15 m apart, the others the furthest ones)
    for (size_t i = 0; i < l.starts.size() + 2; ++i) {
        const Start& s = i < l.starts.size() ? l.starts[i] : l.duel[i - l.starts.size()];
        o += place("PlaceholderObject", "Data/Objects/IGF_Characters/IGF_Guard.xml", s.x / 100.0, s.y / 100.0 + 1.0, s.z / 100.0, 1, 1, 1, s.yaw_deg, id++,
                   "<parameter name=\"Name\" type=\"string\" val=\"arena_spawn\" /><parameter name=\"LocName\" type=\"string\" val=\"" + fmt("gen_%02d", (int)i) + "\" />", " special_type=\"0\"");
    }
    const double pi = 3.14159265358979323846;
    for (const Solid& s : l.solids) {
        const double w = s.half_w / 50.0, d = s.half_d / 50.0, h = s.height / 100.0;
        if (s.kind == Solid::kRock) {
            const Rock* best = nullptr;  // the one that has to be stretched the least, one of the best two
            double cost[6]; int order[6] = {0, 1, 2, 3, 4, 5};
            for (int i = 0; i < 6; ++i) {
                const double a = w / kRocks[i].w, b = h / kRocks[i].h, c = d / kRocks[i].d, hi = std::max(a, std::max(b, c)), lo = std::min(a, std::min(b, c));
                cost[i] = hi / lo + std::fabs(steady::log((hi + lo) / 2)) * 0.5;
            }
            std::sort(order, order + 6, [&](int a, int b) { return cost[a] != cost[b] ? cost[a] < cost[b] : a < b; });
            best = &kRocks[order[dress.range(0, 1)]];
            const double sink = 0.35;  // into the ground, so no edge floats
            // (as wide as its box; its height near its own shape, or it stood there like a tower)
            const double sx = w / best->w, sz = d / best->d, mean = (sx + sz) / 2, sy = std::max(mean * 0.8, std::min(mean * 1.3, (h + sink) / best->h));
            o += place("EnvObject", best->file, s.x / 100.0, s.y / 100.0 + best->h * sy / 2 - sink, s.z / 100.0, sx, sy, sz, s.yaw_deg, id++, "", " color_r=\"0.62\" color_g=\"0.6\" color_b=\"0.55\"");
        } else {
            const double sink = 0.6;
            o += place("EnvObject", "Data/Objects/Buildings/Blocks/blockInterlockingStone.xml", s.x / 100.0, s.y / 100.0 + h / 2 - sink / 2, s.z / 100.0, w / 2, (h + sink) / 2, d / 2, s.yaw_deg, id++, "",
                       s.kind == Solid::kWall ? " color_r=\"0.85\" color_g=\"0.82\" color_b=\"0.75\"" : " color_r=\"1\" color_g=\"0.95\" color_b=\"0.85\"");
        }
    }
    for (int i = 0; i < 36; ++i) {  // the wall nobody sees: 36 panels, just outside the border
        int r = 0;
        for (int k = -1; k <= 3; ++k) r = std::max(r, l.rim[(i * 2 + k + 72) % 72]);
        const double a = (i * 10 + 5) * pi / 180, dist = r / 100.0 + 2.0, half = steady::tan(5 * pi / 180) * (dist + 1) + 0.8;
        o += place("EnvObject", "Data/Objects/invisibleblock.xml", steady::cos(a) * dist, 20, steady::sin(a) * dist, 1, 40, half, -(i * 10 + 5), id++, "", " color_r=\"1\" color_g=\"1\" color_b=\"1\"");
    }
    const std::string t = "Data/Textures/Terrain/_gen/" + name, D = "Data/Textures/Terrain/DetailTextures/";
    auto detail = [&](const char* c, const char* n, const char* m) { return "        <DetailMap colorpath=\"" + D + c + "\" normalpath=\"" + D + n + "\" materialpath=\"Data/Materials/" + m + "\" />\n"; };
    const std::string text = "<?xml version=\"2.0\" ?>\n<Type>saved</Type>\n<Name>" + name + "</Name>\n<Title>" + title + "</Title>\n<Description></Description>\n<Shader>post</Shader>\n<Terrain>\n    <Heightmap>" + t + "_hm.png</Heightmap>\n    <DetailMap></DetailMap>\n    <ColorMap>" + t +
        "_c.png</ColorMap>\n    <WeightMap>" + t + "_w.png</WeightMap>\n    <DetailMaps>\n" + detail("grass.tga", "grass_normal.png", "grass.xml") + detail("chipped_rock.tga", "chipped_rock_normal.tga", "rock.xml") +
        detail("dirt.tga", "dirt_normal.png", "dirt.xml") + detail("grass_stones_c.tga", "grass_stones_n.tga", "gravel.xml") +
        "    </DetailMaps>\n    <DetailObjects>\n        <DetailObject obj_path=\"Data/Objects/Plants/Groundcover/Grass/WildGrass.xml\" weight_path=\"" + t + "_grass.png\" normal_conform=\"0.3\" density=\"5\" min_embed=\"0\" max_embed=\"0\" min_scale=\"0.6\" max_scale=\"1.1\" view_distance=\"40\" jitter_degrees=\"10\" overbright=\"0\" tint_weight=\"1\" />\n    </DetailObjects>\n</Terrain>\n"
        "<OutOfDate NavMesh=\"false\" />\n<AmbientSounds>\n    <Ambient path=\"Data/Sounds/ambient/amb_grassfield_loop\" />\n</AmbientSounds>\n<Script>multi_arena.as</Script>\n<LevelScriptParameters>\n"
        "    <parameter name=\"Achievements\" type=\"string\" val=\"flawless, no_injuries, no_kills\" />\n    <parameter name=\"Level Boundaries\" type=\"int\" val=\"1\" />\n    <parameter name=\"Objectives\" type=\"string\" val=\"destroy_all\" />\n</LevelScriptParameters>\n"
        "<NavMeshParameters generate=\"true\" cell_size=\"0.3\" cell_height=\"0.2\" agent_height=\"1.7\" agent_radius=\"0.4\" agent_max_climb=\"1.5\" agent_max_slope=\"60\" />\n"
        "<Sky>\n    <DomeTexture>Data/Textures/skies/sea_cliffs_sky.tga</DomeTexture>\n    <SunAngularRad>0.15</SunAngularRad>\n    <SunColorAngle>322.925</SunColorAngle>\n    <RayToSun r0=\"0.42\" r1=\"0.66\" r2=\"0.62\" />\n</Sky>\n<ActorObjects>\n" + o + "</ActorObjects>\n<RecentItems />\n";
    return write_file(folder + "/Data/Levels/_gen/" + name + ".xml", text);
}

}  // namespace mapgen
