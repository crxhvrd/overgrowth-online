#include "land.h"
#include "map_png.h"
#include <cstdio>
#include <map>
#include <stdexcept>

namespace land {
using std::string;
template <class... T>
static string fmt(const char* format, T... values) {
    char buf[1024];
    int n = std::snprintf(buf, sizeof(buf), format, values...);
    if (n < 0 || n >= int(sizeof(buf))) throw std::runtime_error("XML field overflow");
    return string(buf, n);
}
static string xyz(Point p) { return fmt("[%.3f,%.3f,%.3f]", p.x, p.y, p.z); }
static string itinerary(const Land& l) {
    auto& r = l.route;
    string s = fmt("{\n \"seed\":\"%llu\", \"landform\":\"%s\", \"length_m\":%.2f, \"max_grade\":%.4f,\n",
                   l.seed, forms[l.form], r.length, r.maxSlope);
    s += " \"start\":" + xyz(r.path.front()) + (r.fords.empty() ? string() : ", \"ford\":" + xyz(r.path[r.fords[0].at])) + ", \"high_point\":" + xyz(r.path[r.high]) +
         ", \"forest_edge\":" + xyz(r.path[r.edge]) + ",\n \"clearings\":[";
    bool first = true;
    for (auto a : r.clearings) {
        if (!first) s += ",";
        first = false;
        s += "\n  {\"centre\":" + xyz(a.centre) + fmt(",\"radius_m\":%.1f}", a.radius);
    }
    s += "],\n \"landmarks\":[";
    for (size_t i = 0; i < l.landmarks.size(); ++i) {
        auto& mark = l.landmarks[i];
        if (i) s += ",";
        s += "\n  {\"name\":\"" + string(mark.name) + "\",\"centre\":" + xyz(mark.site) + "}";
    }
    s += "],\n \"brook_mouths\":[";
    for (size_t i = 0; i < l.brooks.size(); ++i) {
        if (i) s += ",";
        s += xyz(l.brooks[i].bed.front());
    }
    s += "],\n \"route_xyz\":[";
    for (size_t i = 0; i < r.path.size(); ++i) {
        if (i) s += ",";
        if (i % 8 == 0) s += "\n  ";
        s += xyz(r.path[i]);
    }
    return s + "]\n}\n";
}

struct LayerSpec {
    const char *name, *file;
    float density, lo, hi, conform;
    int distance;
    float tint;  // how much of the ground's colour it takes: grass some; flowers and seed heads none (they went cyan)
};
// (the flowers as dense as in spring: a third of them stand in summer, Weather::Stands)
static const LayerSpec layers[Layers] = {
    {"grass", "Forest/turf.xml", 2.5f, .62f, 1.2f, .8f, 28, .6f},
    {"tall", "Forest/tall_turf.xml", 1.5f, .7f, 1.25f, .6f, 30, .6f},
    {"flowers", "Plants/Groundcover/wildflowers/blue_wildflower.xml", 6.0f, .55f, 1.05f, .32f, 28, 0},
    {"seed", "Plants/Groundcover/GrassSeed.xml", .5f, .4f, .72f, .3f, 30, .5f},
    {"ferns", "Plants/Trees/temperate/low_fern_.xml", 1.4f, .26f, .58f, .5f, 30, .5f},
    {"gravel", "Environment/Rocks/lichen_rock_e.xml", 2.8f, .07f, .3f, 1, 30, .9f},
    {"litter", "Plants/Trees/temperate/dead_bough.xml", .28f, .08f, .36f, 1, 28, .3f},
    {"yellow", "Forest/flower_yellow.xml", 7.6f, .5f, 1.0f, .32f, 28, 0},
    {"white", "Forest/flower_white.xml", 7.0f, .5f, 1.0f, .32f, 28, 0},
    {"pink", "Forest/flower_pink.xml", 6.0f, .55f, 1.05f, .32f, 28, 0},
    {"brush", "Forest/wisps.xml", 1.9f, .7f, 1.4f, .5f, 30, .65f},
    {"tufts", "Forest/straw.xml", 1.7f, .65f, 1.25f, .6f, 30, .8f},
    {"herbs", "Forest/creeper.xml", 1.5f, .6f, 1.25f, 1, 26, .5f},
    {"leaves", "Forest/fallen_leaves.xml", 2.8f, .7f, 1.2f, 1, 13, 0},
    {"bushes", "Plants/Groundcover/HoneySuckle.xml", .6f, .32f, .78f, .3f, 34, .5f},
    {"weeds", "Plants/Groundcover/ForkedWeed.xml", .3f, .4f, .8f, .4f, 26, .5f},
    {"sprigs", "Forest/sprig.xml", 3.6f, .4f, .9f, .6f, 18, .6f},  // (small tufts: they close the turf and fray its edges)
    {"blades", "Forest/blades.xml", 1.6f, .7f, 1.3f, .8f, 7, .6f},  // (real blades, near by; farther off the cards do)
    {"cattails", "Forest/cattails.xml", .9f, .62f, 1.12f, .05f, 45, .1f}};

static string header(const string& name, const Land& l) {
    string t = "Data/Textures/Terrain/_gen/" + name;
    string s = "<?xml version=\"2.0\" ?>\n<Type>saved</Type>\n<Name>" + name + "</Name>\n<Title>" + forms[l.form] + " " + std::to_string(l.seed) +
               "</Title>\n<Description></Description>\n<Shader>post</Shader>\n<Terrain>\n    <Heightmap>" + t +
               "_hm.png</Heightmap>\n"
               "    <DetailMap></DetailMap>\n    <ColorMap>" +
               t + "_c.png</ColorMap>\n    <WeightMap>" + t + "_w.png</WeightMap>\n    <DetailMaps>\n";
    auto detail = [&](string c, string n, string m) {
        string d = "Data/Textures/OvergrowthOnline/ground/";  // (scans, at their true size: Tools/materials/make_ground.py)
        s += "        <DetailMap colorpath=\"" + d + c + "\" normalpath=\"" + d + n + "\" materialpath=\"Data/Materials/" + m + ".xml\" />\n";
    };
    detail("turf_200cm_c.png", "turf_200cm_n.png", "grass");
    detail("rock_540cm_c.png", "rock_540cm_n.png", "rock");
    detail("litter_230cm_c.png", "litter_230cm_n.png", "dirt");
    if (l.sand > 0 || l.blown > 0)
        detail("sand_180cm_c.png", "sand_180cm_n.png", "sand");
    else
        detail("gravel_290cm_c.png", "gravel_290cm_n.png", "gravel");
    s += "    </DetailMaps>\n    <DetailObjects>\n";
    for (auto a : layers) {
        if (!l.baked && string(a.file).find("Forest/") == 0) continue;
        const bool stone = string(a.name) == "gravel";  // (bedded in the ground: they stood on it like half eggs)
        s += fmt("        <DetailObject obj_path=\"Data/Objects/%s\" weight_path=\"%s_%s.png\" normal_conform=\"%.2f\" density=\"%.2f\" min_embed=\"%.2f\" max_embed=\"%.2f\" min_scale=\"%.2f\" max_scale=\"%.2f\" view_distance=\"%d\" jitter_degrees=\"9\" overbright=\"0.08\" tint_weight=\"%.2f\" />\n",
                 a.file, t.c_str(), a.name, a.conform, a.density, stone ? .3f : 0.f, stone ? .55f : .06f, a.lo, a.hi, a.distance, a.tint);
    }
    return s + R"(    </DetailObjects>
</Terrain>
<OutOfDate NavMesh="false" />
<AmbientSounds>
    <Ambient path="Data/Sounds/ambient/amb_grassfield_loop" />
</AmbientSounds>
<Script></Script>
<LevelScriptParameters>
    <parameter name="Fog amount" type="float" val=")" + fmt("%.2f", l.look.fog) + R"(" />
    <parameter name="Season" type="float" val=")" + fmt("%.2f", l.look.season) + R"(" />
    <parameter name="Custom Shader" type="string" val="#NATURAL #PBR #TERRAIN_NO_EDGE_FADE" />
</LevelScriptParameters>
<NavMeshParameters generate="true" cell_size="0.4" cell_height="0.2" agent_height="1.7" agent_radius="0.4" agent_max_climb="1.5" agent_max_slope="50" />
<Sky>
    <DomeTexture>Data/Textures/skies/)" + string(l.look.sky) + R"(</DomeTexture>
    <SunAngularRad>0.15</SunAngularRad>
    )" + fmt("<SunColorAngle>%.3f</SunColorAngle>\n    <RayToSun r0=\"%.4f\" r1=\"%.4f\" r2=\"%.4f\" />", l.look.sunTint, l.look.sunX, l.look.sunY, l.look.sunZ) + R"(
</Sky>
<ActorObjects>
)";
}

struct Level {
    string xml;
    int id = 0, triangles = 0;
    vector<int> load;
    void object(const char* tag, const string& file, Point p, Point scale, float qy = 0, float qw = 1, Point colour = {1, 1, 1}, float qx = 0, bool player = false, float qz = 0) {
        xml += fmt("    <%s id=\"%d\" t0=\"%.5f\" t1=\"%.5f\" t2=\"%.5f\" s0=\"%.6f\" s1=\"%.6f\" s2=\"%.6f\" q0=\"%.8f\" q1=\"%.8f\" q2=\"%.8f\" q3=\"%.8f\"",
                   tag, ++id, p.x, p.y, p.z, scale.x, scale.y, scale.z, qx, qy, qz, qw);
        if (!file.empty()) xml += fmt(" type_file=\"%s\" color_r=\"%.4f\" color_g=\"%.4f\" color_b=\"%.4f\"", file.c_str(), colour.x, colour.y, colour.z);
        if (player) xml += " is_player=\"1\"";
        xml += "><parameters /></" + string(tag) + ">\n";
    }
    void part(const Object& o, const string& file, Point offset, Point colour, int tris) {
        float a = 1 - 2 * o.qy * o.qy, b = 2 * o.qy * o.qw, s = o.scale;
        Point p = {o.foot.x + s * (a * offset.x + b * offset.z), o.foot.y + s * offset.y, o.foot.z + s * (a * offset.z - b * offset.x)};
        object("EnvObject", file, p, {s, s, s}, o.qy, o.qw, {colour.x * o.tint, colour.y * o.tint, colour.z * o.tint});
        triangles += tris;
    }
};

// A brook's water: one surface from the spring to the river, its edges inside the banks. Its texture coordinates are metres
// across the stream and up along it, which the shader lets flow (envobject.frag, BROOK).
static int water(const Brook& b, const string& folder, const string& name, Point* centre) {
    const int n = int(b.line.size()), across = 6;
    vector<Point> v, normals;
    for (int i = 0; i < n; ++i) {
        auto &a = b.line[max(0, i - 2)], &c = b.line[min(n - 1, i + 2)], &p = b.line[i];
        const float run = max(.1f, len(c.x - a.x, c.z - a.z)), dx = (c.x - a.x) / run, dz = (c.z - a.z) / run, rise = (c.y - a.y) / run, up = 1 / std::sqrt(1 + rise * rise);
        const float y = p.y - .4f * smooth(1.3f, 0, b.line.back().along - p.along);  // (the spring: out from under the gravel)
        for (int k = 0; k <= across; ++k) {
            const float off = (2.f * k / across - 1) * (p.half + .5f);
            v.push_back({p.x - dz * off, y, p.z + dx * off});
            normals.push_back({-rise * dx * up, up, -rise * dz * up});
        }
    }
    Point lo = v[0], hi = v[0];
    for (auto& p : v) {
        lo = {min(lo.x, p.x), min(lo.y, p.y), min(lo.z, p.z)};
        hi = {max(hi.x, p.x), max(hi.y, p.y), max(hi.z, p.z)};
    }
    *centre = {.5f * (lo.x + hi.x), .5f * (lo.y + hi.y), .5f * (lo.z + hi.z)};
    string mesh;
    for (auto& p : v) mesh += fmt("v %.4f %.4f %.4f\n", p.x - centre->x, p.y - centre->y, p.z - centre->z);
    for (int i = 0; i < n; ++i)
        for (int k = 0; k <= across; ++k) mesh += fmt("vt %.4f %.4f\n", (2.f * k / across - 1) * (b.line[i].half + .5f), b.line[i].along);
    for (auto& p : normals) mesh += fmt("vn %.4f %.4f %.4f\n", p.x, p.y, p.z);
    int triangles = 0;
    auto face = [&](int a, int c, int d) {
        const Point &p = v[a], &q = v[c], &r = v[d];
        if ((q.z - p.z) * (r.x - p.x) - (q.x - p.x) * (r.z - p.z) < 0) std::swap(c, d);  // (facing up)
        mesh += fmt("f %d/%d/%d %d/%d/%d %d/%d/%d\n", a + 1, a + 1, a + 1, c + 1, c + 1, c + 1, d + 1, d + 1, d + 1);
        ++triangles;
    };
    for (int i = 0; i + 1 < n; ++i)
        for (int k = 0; k < across; ++k) {
            const int a = i * (across + 1) + k, c = a + across + 1;
            face(a, a + 1, c + 1);
            face(a, c + 1, c);
        }
    const string object = "<?xml version=\"1.0\" ?>\n<Object>\n    <flags no_collision = \"true\" transparent = \"true\" double_sided = \"true\" dynamic = \"true\"/>\n    <Model>Data/Models/_gen/" + name +
                          ".obj</Model>\n    <ColorMap>Data/Textures/ps_clouds_nocompress.tga</ColorMap>\n    <NormalMap>Data/Textures/water_foam.jpg</NormalMap>\n"
                          "    <ShaderName>envobject #TANGENT #WATER #BROOK</ShaderName>\n</Object>\n";
    if (!mapgen::write_file(folder + "/Data/Models/_gen/" + name + ".obj", mesh) || !mapgen::write_file(folder + "/Data/Objects/_gen/" + name + ".xml", object))
        throw std::runtime_error("Cannot write " + name);
    return triangles;
}

// Open water (river, lake, sea): a sheet over every cell of it and a little into its banks, at the height the land gives it. Wide level
// parts in big squares. The shader takes its pattern from the place in the world.
static int sheet(const Land& l, const string& folder, const string& name, Point* centre) {
    constexpr int kBig = 16, kSmall = 2;
    vector<Point> v;
    vector<int> quads;
    std::map<std::pair<int, int>, int> known;
    auto corner = [&](int x, int z) {
        auto found = known.emplace(std::make_pair(x, z), int(v.size()));
        if (found.second) v.push_back({float(x), l.cell(std::clamp(x, -H, H - 1), std::clamp(z, -H, H - 1)).water, float(z)});
        return found.first->second;
    };
    auto quad = [&](int x, int z, int size) { quads.insert(quads.end(), {corner(x, z), corner(x, z + size), corner(x + size, z + size), corner(x + size, z)}); };
    for (int z = -H; z < H; z += kBig)
        for (int x = -H; x < H; x += kBig) {
            float least = Dry, most = -Dry, lo = 1e9f, hi = -1e9f;
            for (int b = 0; b <= kBig; ++b)
                for (int a = 0; a <= kBig; ++a) {
                    auto& c = l.cell(min(H - 1, x + a), min(H - 1, z + b));
                    least = min(least, c.bank);
                    most = max(most, c.bank);
                    lo = min(lo, c.water);
                    hi = max(hi, c.water);
                }
            if (least > 1) continue;
            if (most < 0 && hi - lo < .002f) {
                quad(x, z, kBig);
                continue;
            }
            for (int b = 0; b < kBig; b += kSmall)
                for (int a = 0; a < kBig; a += kSmall) {
                    least = Dry;
                    lo = 1e9f;
                    hi = -1e9f;
                    for (int k = 0; k < 9; ++k) {
                        auto& c = l.cell(min(H - 1, x + a + k % 3), min(H - 1, z + b + k / 3));
                        least = min(least, c.bank);
                        lo = min(lo, c.water);
                        hi = max(hi, c.water);
                    }
                    if (least < 1 && hi - lo < .6f) quad(x + a, z + b, kSmall);
                }
        }
    if (quads.empty()) return 0;
    if (l.sea) {  // on to the horizon
        float level = 1e9f;
        for (int i = 0; i < N * N; ++i)
            if (l.cells[i].bank < -2 && (i % N < 2 || i % N > N - 3 || i / N < 2 || i / N > N - 3)) level = min(level, l.cells[i].water);
        constexpr int kTile = 256, kFar = 3072;
        if (level < 1e8f)
            for (int z = -kFar; z < kFar; z += kTile)
                for (int x = -kFar; x < kFar; x += kTile) {
                    if (x >= -H && x < H && z >= -H && z < H) continue;
                    const int n = int(v.size());
                    v.insert(v.end(), {{float(x), level, float(z)}, {float(x), level, float(z + kTile)}, {float(x + kTile), level, float(z + kTile)}, {float(x + kTile), level, float(z)}});
                    quads.insert(quads.end(), {n, n + 1, n + 2, n + 3});
                }
    }
    Point lo = v[0], hi = v[0];
    for (auto& p : v) {
        lo = {min(lo.x, p.x), min(lo.y, p.y), min(lo.z, p.z)};
        hi = {max(hi.x, p.x), max(hi.y, p.y), max(hi.z, p.z)};
    }
    *centre = {.5f * (lo.x + hi.x), .5f * (lo.y + hi.y), .5f * (lo.z + hi.z)};
    string mesh;
    mesh.reserve(v.size() * 60);
    for (auto& p : v) mesh += fmt("v %.3f %.4f %.3f\n", p.x - centre->x, p.y - centre->y, p.z - centre->z);
    for (auto& p : v) mesh += fmt("vt %.4f %.4f\n", p.x * .1f, -p.z * .1f);
    mesh += "vn 0 1 0\n";
    for (size_t i = 0; i < quads.size(); i += 4) {
        const int a = quads[i] + 1, b = quads[i + 1] + 1, c = quads[i + 2] + 1, d = quads[i + 3] + 1;
        mesh += fmt("f %d/%d/1 %d/%d/1 %d/%d/1\nf %d/%d/1 %d/%d/1 %d/%d/1\n", a, a, b, b, c, c, a, a, c, c, d, d);
    }
    const string object = "<?xml version=\"1.0\" ?>\n<Object>\n    <flags no_collision = \"true\" transparent = \"true\" double_sided = \"true\" dynamic = \"true\"/>\n    <Model>Data/Models/_gen/" + name +
                          ".obj</Model>\n    <ColorMap>Data/Textures/ps_clouds_nocompress.tga</ColorMap>\n    <NormalMap>Data/Textures/water_foam.jpg</NormalMap>\n"
                          "    <ShaderName>envobject #TANGENT #WATER</ShaderName>\n</Object>\n";
    if (!mapgen::write_file(folder + "/Data/Models/_gen/" + name + ".obj", mesh) || !mapgen::write_file(folder + "/Data/Objects/_gen/" + name + ".xml", object))
        throw std::runtime_error("Cannot write " + name);
    return int(quads.size() / 2);
}

static string level(const Land& l, const string& folder, const string& name, bool quiet) {
    auto& r = l.route;
    Level out;
    out.xml = header(name, l);
    out.xml.reserve(22000000);
    Point start = r.path.front();
    Point lo = start, hi = start;
    for (auto p : r.path) {
        lo = {min(lo.x, p.x), min(lo.y, p.y), min(lo.z, p.z)};
        hi = {max(hi.x, p.x), max(hi.y, p.y), max(hi.z, p.z)};
    }
    out.object("NavmeshRegionObject", "", {.5f * (lo.x + hi.x), .5f * (lo.y + hi.y), .5f * (lo.z + hi.z)}, {hi.x - lo.x + 60, hi.y - lo.y + 50, hi.z - lo.z + 60});
    out.object("CameraObject", "", {start.x - 4, start.y + 3, start.z}, {1, 1, 1}, -.70710678f, .70710678f);
    // Editor +Z is the player's forward vector. Aim along the first 12 m of path.
    Point ahead = {r.path[12].x - start.x, 0, r.path[12].z - start.z};
    if (l.cell(grid(start.x), grid(start.z)).bank < 130) {  // by water: facing it, a little along the path
        const int x = grid(start.x), z = grid(start.z);
        const float nx = l.cell(x - 8, z).bank - l.cell(x + 8, z).bank, nz = l.cell(x, z - 8).bank - l.cell(x, z + 8).bank, d = max(.1f, len(nx, nz)), a = max(.1f, len(ahead.x, ahead.z));
        ahead = {ahead.x / a + 1.6f * nx / d, 0, ahead.z / a + 1.6f * nz / d};
    }
    const float facing = .5f * steady::atan2(ahead.x, ahead.z);
    out.object("ActorObject", "Data/Objects/IGF_Characters/IGF_TurnerActor.xml", {start.x, start.y + 1.15f, start.z}, {1, 1, 1}, steady::sin(facing), steady::cos(facing), {1, 1, 1}, 0, true);
    for (float sign : {-1.f, 1.f}) {
        out.object("EnvObject", "Data/Objects/invisibleblock.xml", {sign * wall, 100, 0}, {1, 131, wall + 2});
        out.object("EnvObject", "Data/Objects/invisibleblock.xml", {0, 100, sign * wall}, {wall + 2, 131, 1});
    }
    {
        Point centre;
        out.triangles = 48 + sheet(l, folder, name + "_water", &centre);
        if (out.triangles > 48) out.object("EnvObject", "Data/Objects/_gen/" + name + "_water.xml", centre, {1, 1, 1}, 0, 1, {.22f, .39f, .62f});
    }
    for (size_t i = 0; i < l.brooks.size(); ++i) {
        Point centre;
        out.triangles += water(l.brooks[i], folder, name + "_brook" + std::to_string(i), &centre);
        out.object("EnvObject", "Data/Objects/_gen/" + name + "_brook" + std::to_string(i) + ".xml", centre, {1, 1, 1}, 0, 1, {.22f, .39f, .62f});
    }
    int counts[Kinds] = {}, distant = 0;
    out.load.resize(r.path.size(), 60);
    for (auto& o : l.objects) {
        ++counts[o.kind];
        int before = out.triangles;
        if (o.kind == Tree && l.baked) {
            auto& parts = trees[o.model].parts;
            for (size_t i = 0; i < parts.size(); ++i) {
                // (whole: every part but the last; beyond reach: that far crown on its trunk)
                if (o.distant ? i != 0 && i + 1 != parts.size() : i + 1 == parts.size()) continue;
                auto& p = parts[i];
                const bool bark = i == 0 || string(p.file).find("_more") != string::npos || o.model == 2 || o.model == 5;
                const Point season = bark ? Point{1, 1, 1} : o.model >= 3 ? l.look.needle : l.look.leaf;
                out.part(o, p.file, p.centre, {p.tint.x * season.x, p.tint.y * season.y, p.tint.z * season.z}, p.tris);
            }
        } else if (o.kind >= Stone) {
            auto& m = models[o.model];
            // Apply the dip in world space after turning the face downhill.
            float s = steady::sin(.5f * l.dip), c = steady::cos(.5f * l.dip);
            Point centre = {o.foot.x, o.foot.y + .5f * o.height, o.foot.z};
            out.object("EnvObject", string("Data/Objects/") + m.file, centre, {o.sx, o.scale, o.mirrored ? -o.sz : o.sz},
                       c * o.qy, c * o.qw, {o.tint, o.tint, .97f * o.tint}, -s * o.qy, false, s * o.qw);
            out.triangles += m.tris;
        } else {
            auto& m = models[o.model];
            Point tint = o.kind == Tree ? Point{.61f, .74f, .55f} : Point{.94f, 1.0f, .76f};
            out.part(o, string("Data/Objects/") + m.file, {m.dx, m.height * .5f, m.dz}, tint, m.tris);
        }
        if (o.distant) ++distant;
        // Conservative local sum. Include the entire tree, even mutually exclusive LODs.
        for (size_t i = 0; i < r.path.size(); ++i)
            if (sq(r.path[i].x - o.foot.x) + sq(r.path[i].z - o.foot.z) <= 22500)
                out.load[i] += out.triangles - before;
    }
    int light = counts[Shrub], small = counts[Shrub] + int(l.props.size());
    for (auto& p : l.props) {
        auto& m = *p.mesh;
        const bool dark = string(m.file).find("tall_fern_green") != string::npos;  // (the game's texture of it is nearly black)
        out.object("EnvObject", string("Data/Objects/") + m.file, p.centre, p.scale, p.qy, p.qw,
                   {p.tint * (dark ? 3.2f : 1), p.tint * (dark ? 2.5f : 1), p.tint * (dark ? 2.1f : 1)}, p.qx, false, p.qz);
        out.triangles += m.tris;
        light += m.tris < 600;
        for (size_t i = 0; i < r.path.size(); ++i)
            if (sq(r.path[i].x - p.centre.x) + sq(r.path[i].z - p.centre.z) <= 22500)
                out.load[i] += m.tris;
    }
    int worst = *std::max_element(out.load.begin(), out.load.end());
    if (!quiet) std::printf("  trees %d (%d distant), bushes %d, stones %d, cliffs %d, small %d (%d under 600), objects %d, mesh tris %d, worst 150m %d\n",
                            counts[Tree], distant, counts[Shrub], counts[Stone], counts[Crag], small, light, out.id, out.triangles, worst);
    // (the sums count a tree's near, middle and far leaves together, of which one is drawn: only a guard against a runaway)
    if (out.id > 70000 || small > 25000 || counts[Tree] > 14000 || out.triangles > 60000000 || worst > 8000000)
        throw std::runtime_error("placement budget exceeded");
    return out.xml + "</ActorObjects>\n<RecentItems />\n";
}

void output(const Land& l, const string& folder, bool quiet) {
    string name = "l_" + std::to_string(l.seed);
    string base = folder + "/Data/Textures/Terrain/_gen/" + name;
    string data = folder + "/Data/Levels/_gen/" + name;
    string xml = level(l, folder, name, quiet);
    vector<uint8_t> pixels(N * N * 2);
    // AssetPreload flips stb input, then HeightmapImage::LoadData reverses rows again.
    // Unlike the colour and weight textures (envobject.vert), file row zero is south.
    for (int i = 0; i < N * N; ++i) {
        int v = int(l.cell(i % N - H, i / N - H).y * 160 + 22400.5f);
        pixels[i * 2] = uint8_t(v >> 8);
        pixels[i * 2 + 1] = uint8_t(v);
    }
    auto png = [&](string suffix, int channels, int bits, const vector<uint8_t>& bytes) {
        string path = base + "_" + suffix + ".png";
        if (!mapgen::write_png(path, N, N, channels, bits, bytes)) throw std::runtime_error("Cannot write " + path);
    };
    png("hm", 1, 16, pixels);
    // The drawn ground itself: the game would thin the heights to just this, taking 2 seconds (Terrain::CalculateSimplifiedTerrain)
    const int head[4] = {0x444E5247, 1, int(l.meshVerts.size() / 3), int(l.meshFaces.size() / 3)};
    string mesh(reinterpret_cast<const char*>(head), sizeof(head));
    mesh.append(reinterpret_cast<const char*>(l.meshVerts.data()), l.meshVerts.size() * sizeof(float));
    mesh.append(reinterpret_cast<const char*>(l.meshFaces.data()), l.meshFaces.size() * sizeof(int));
    if (!mapgen::write_file(base + "_hm.png.ground", mesh)) throw std::runtime_error("Cannot write " + base);
    png("c", 3, 8, l.colour);
    png("w", 3, 8, l.weight);
    // DetailObjectSurface samples through ImageSampler, not a GPU texture.
    // GetPixel indexes [u * height + v] after stb's flip. Compensate for
    // GetInterpolatedColorUV's (+0.5, +1) shift in the same coordinate system.
    pixels.resize(N * N);
    for (int j = 0; j < Layers; ++j) {
        auto& mask = l.masks[j];
        for (int row = 0; row < N; ++row)
            for (int col = 0; col < N; ++col) {
                int x = 511 - row, z = max(-512, col - 513);
                pixels[row * N + col] = uint8_t((mask[at(x, z)] + mask[at(max(-512, x - 1), z)] + 1) / 2);
            }
        png(layers[j].name, 1, 8, pixels);
    }
    if (!mapgen::write_file(data + ".json", itinerary(l)) || !mapgen::write_file(data + ".xml", xml))
        throw std::runtime_error("Cannot write " + data);
}
}  // namespace land
