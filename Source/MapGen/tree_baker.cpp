#include "tree_baker.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <numeric>
#include <sstream>

namespace mapgen {
namespace {

namespace fs = std::filesystem;

struct V3 { double x = 0, y = 0, z = 0; };
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
double len(V3 a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
V3 unit(V3 a) { const double l = len(a); return l > 1e-12 ? a * (1 / l) : V3{0, 1, 0}; }

struct Corner { V3 p, n; double u, v; };
struct Tri { Corner c[3]; int cluster; };
struct Mesh { std::vector<Tri> tris; int clusters = 0; };
double area(const Tri& t) { return len(cross(t.c[1].p - t.c[0].p, t.c[2].p - t.c[0].p)) / 2; }

struct Box {
    V3 lo{1e30, 1e30, 1e30}, hi{-1e30, -1e30, -1e30};
    void add(V3 p) { lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; }
    V3 middle() const { return (lo + hi) * 0.5; }
};
Box box_of(const std::vector<Tri>& t) { Box b; for (const Tri& a : t) for (const Corner& c : a.c) b.add(c.p); return b; }

bool read_text(const std::string& path, std::string* s) {
    std::ifstream f(fs::u8path(path), std::ios::binary);
    if (!f) return false;
    std::stringstream b; b << f.rdbuf(); *s = b.str();
    return true;
}
std::string node(const std::string& s, const char* name) {  // <Name> text </Name>
    const std::string open = std::string("<") + name + ">";
    const size_t i = s.find(open), j = s.find(std::string("</") + name, i);
    if (i == std::string::npos || j == std::string::npos) return "";
    std::string t = s.substr(i + open.size(), j - i - open.size());
    const size_t a = t.find_first_not_of(" \t\r\n"), b = t.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : t.substr(a, b - a + 1);
}
std::string attribute(const std::string& tag, const std::string& name) {  // (whole names: " s0=")
    for (size_t i = tag.find(name + "=\""); i != std::string::npos; i = tag.find(name + "=\"", i + 1))
        if (i > 0 && isspace((unsigned char)tag[i - 1])) { const size_t a = i + name.size() + 2; return tag.substr(a, tag.find('"', a) - a); }
    return "";
}
double number(const std::string& tag, const char* name, double other) { const std::string v = attribute(tag, name); return v.empty() ? other : strtod(v.c_str(), nullptr); }

// The engine's reading of an .obj, the model moved to its box's middle
bool read_obj(const std::string& path, Mesh* m) {
    std::string s;
    if (!read_text(path, &s)) return false;
    std::vector<V3> v, n; std::vector<std::pair<double, double>> t;
    std::vector<int> root; std::map<std::array<int64_t, 3>, int> same; std::vector<int> joint;
    auto find = [&](int a) { while (root[a] != a) a = root[a] = root[root[a]]; return a; };
    std::vector<int> first;
    for (size_t i = 0; i < s.size();) {
        size_t e = s.find('\n', i); if (e == std::string::npos) e = s.size();
        const std::string line = s.substr(i, e - i); i = e + 1;
        const char* p = line.c_str(); while (*p == ' ' || *p == '\t') ++p;
        char* q;
        if (p[0] == 'v' && (p[1] == ' ' || p[1] == 'n')) {
            V3 a; p += p[1] == 'n' ? 2 : 1; a.x = strtod(p, &q); a.y = strtod(q, &q); a.z = strtod(q, &q);
            if (line.find("vn") != std::string::npos) { n.push_back(a); continue; }
            v.push_back(a);
            const std::array<int64_t, 3> key = {std::llround(a.x * 10000), std::llround(a.y * 10000), std::llround(a.z * 10000)};
            auto it = same.emplace(key, (int)root.size()); if (it.second) root.push_back((int)root.size());
            joint.push_back(it.first->second);
        } else if (p[0] == 'v' && p[1] == 't') {
            const double a = strtod(p + 2, &q), b = strtod(q, &q); t.push_back({a, b});
        } else if (p[0] == 'f' && (p[1] == ' ' || p[1] == '\t')) {
            std::vector<std::array<int, 3>> c;
            for (p += 1; *p;) {
                while (*p == ' ' || *p == '\t' || *p == '\r') ++p;
                if (!*p) break;
                std::array<int, 3> k = {0, 0, 0};
                for (int j = 0; j < 3; ++j) { k[j] = (int)strtol(p, &q, 10); p = q; if (*p != '/') break; ++p; }
                while (*p && *p != ' ' && *p != '\t' && *p != '\r') ++p;
                for (int j = 0; j < 3; ++j) { const int size = (int)(j == 0 ? v.size() : j == 1 ? t.size() : n.size()); k[j] = k[j] < 0 ? size + k[j] : k[j] - 1; if (k[j] >= size) k[j] = -1; }
                if (k[0] < 0) return false;
                c.push_back(k);
            }
            for (size_t j = 1; j + 1 < c.size(); ++j) {
                Tri a; const std::array<int, 3>* k[3] = {&c[0], &c[j], &c[j + 1]};
                for (int w = 0; w < 3; ++w) {
                    a.c[w].p = v[(*k[w])[0]]; a.c[w].u = (*k[w])[1] >= 0 ? t[(*k[w])[1]].first : 0; a.c[w].v = (*k[w])[1] >= 0 ? t[(*k[w])[1]].second : 0;
                    a.c[w].n = (*k[w])[2] >= 0 ? n[(*k[w])[2]] : V3{0, 0, 0};
                }
                const V3 flat = unit(cross(a.c[1].p - a.c[0].p, a.c[2].p - a.c[0].p));
                for (Corner& w : a.c) if (len(w.n) < 1e-6) w.n = flat;
                root[find(joint[(*k[1])[0]])] = find(joint[(*k[0])[0]]); root[find(joint[(*k[2])[0]])] = find(joint[(*k[0])[0]]);
                first.push_back(joint[(*k[0])[0]]); m->tris.push_back(a);
            }
        }
    }
    if (m->tris.empty()) return false;
    std::map<int, int> ids;
    for (size_t i = 0; i < m->tris.size(); ++i) m->tris[i].cluster = ids.emplace(find(first[i]), (int)ids.size()).first->second;
    m->clusters = (int)ids.size();
    const V3 c = box_of(m->tris).middle();
    for (Tri& a : m->tris) for (Corner& w : a.c) w.p = w.p - c;
    return true;
}

struct Object { std::string xml, color, shader; Mesh mesh; };

struct Group { std::string xml; bool plant = false, turned = false; std::vector<Tri> tris; int clusters = 0; double area = 0, tint[3] = {0, 0, 0}; };

struct Placed {  // an object's place: q as the levels have it, scale per axis
    V3 t, s; double q[4];
    bool matrix = false; double r[16] = {};  // (or, in the older files the prefabs are, r0..r15: the turn's matrix by columns, as GetTSRinfo reads it)
    V3 turn(V3 p) const {
        if (matrix) return {r[0] * p.x + r[4] * p.y + r[8] * p.z, r[1] * p.x + r[5] * p.y + r[9] * p.z, r[2] * p.x + r[6] * p.y + r[10] * p.z};
        const V3 u{q[0], q[1], q[2]}; const V3 a = cross(u, p) * 2;
        return p + a * q[3] + cross(u, a);
    }
    bool turned() const {
        if (matrix) return std::abs(r[1]) + std::abs(r[2]) + std::abs(r[4]) + std::abs(r[6]) + std::abs(r[8]) + std::abs(r[9]) > 0.02;
        return std::abs(q[0]) + std::abs(q[1]) + std::abs(q[2]) > 0.02;
    }
};

// Each cluster's cards drawn in about their own middles
std::vector<Tri> shrunk(std::vector<Tri> all, double k) {
    for (Tri& t : all) {
        const V3 m = (t.c[0].p + t.c[1].p + t.c[2].p) * (1.0 / 3.0);
        for (Corner& c : t.c) c.p = m + (c.p - m) * k;
    }
    return all;
}

// Clusters left out, the others enlarged so that as much leaf is seen; the crown keeps its size
std::vector<Tri> thinner(const std::vector<Tri>& all, int clusters, int want_tris, double most) {
    std::vector<double> area_of(clusters, 0); std::vector<int> count(clusters, 0); std::vector<V3> middle(clusters); std::vector<int> order(clusters);
    double total = 0;
    for (const Tri& t : all) { const double a = area(t); area_of[t.cluster] += a; ++count[t.cluster]; total += a; for (const Corner& c : t.c) middle[t.cluster] = middle[t.cluster] + c.p * (1.0 / 3); }
    for (int i = 0; i < clusters; ++i) middle[i] = count[i] ? middle[i] * (1.0 / count[i]) : middle[i];
    // evenly over the crown: repeatedly the cluster furthest from those kept, big ones before small
    std::vector<double> away(clusters, 1e30); std::vector<char> kept(clusters, 0);
    const double usual = total / std::max(1, clusters);
    int tris = 0; double got = 0;
    for (int n = 0; n < clusters && tris < want_tris; ++n) {
        int best = -1; double most_so_far = -1;
        for (int i = 0; i < clusters; ++i) if (!kept[i] && count[i]) {
            const double worth = std::min(away[i], 1e6) * std::sqrt(std::min(2.0, area_of[i] / usual)) / std::sqrt(1 + count[i] / 12.0);
            if (worth > most_so_far) { most_so_far = worth; best = i; }
        }
        if (best < 0) break;
        kept[best] = 1; tris += count[best]; got += area_of[best];
        for (int i = 0; i < clusters; ++i) away[i] = std::min(away[i], len(middle[i] - middle[best]));
    }
    const double grow = std::min(most, std::sqrt(total / std::max(got, 1e-9)));
    const Box was = box_of(all); const V3 heart = was.middle();
    std::vector<Tri> out;
    for (const Tri& t : all) if (kept[t.cluster]) {
        Tri a = t;
        for (Corner& c : a.c) c.p = middle[t.cluster] + (c.p - middle[t.cluster]) * grow;
        out.push_back(a);
    }
    const Box now = box_of(out);
    const double kx = (was.hi.x - was.lo.x) / (now.hi.x - now.lo.x), ky = (was.hi.y - was.lo.y) / (now.hi.y - now.lo.y), kz = (was.hi.z - was.lo.z) / (now.hi.z - now.lo.z);
    for (Tri& t : out) for (Corner& c : t.c) {
        const V3 d = c.p - now.middle();
        c.p = heart + V3{d.x * std::min(1.0, kx), d.y * std::min(1.0, ky), d.z * std::min(1.0, kz)};
    }
    return out;
}

// A crown is lit as one round thing, not as a heap of cards: normals mostly outward
void round_light(std::vector<Tri>* tris, double how_much) {
    const Box b = box_of(*tris); const V3 c = b.middle() - V3{0, (b.hi.y - b.lo.y) * 0.2, 0};
    const double w = std::max(1e-6, (b.hi.x - b.lo.x + b.hi.z - b.lo.z) / 4), h = std::max(1e-6, (b.hi.y - b.lo.y) / 2);
    for (Tri& t : *tris) for (Corner& k : t.c) {
        const V3 d = k.p - c; const V3 out = unit({d.x / w, d.y / h, d.z / w});
        V3 n = unit(k.n); if (n.x * out.x + n.y * out.y + n.z * out.z < 0) n = n * -1;
        k.n = unit(n * (1 - how_much) + out * how_much);
    }
}

bool write_text(const std::string& path, const std::string& s) {
    std::error_code e; fs::create_directories(fs::u8path(path).parent_path(), e);
    std::ofstream f(fs::u8path(path), std::ios::binary); f.write(s.data(), (std::streamsize)s.size());
    return (bool)f;
}

std::string fmt(const char* f, double a) { char b[48]; snprintf(b, sizeof b, f, a); for (char* p = b; *p; ++p) if (*p == ',') *p = '.'; return b; }

bool write_obj(const std::string& path, const std::vector<Tri>& tris) {
    std::string v, vt, vn, f; std::map<std::string, int> seen[3]; std::string* lists[3] = {&v, &vt, &vn};
    auto index = [&](int which, const std::string& line) { auto it = seen[which].emplace(line, (int)seen[which].size() + 1); if (it.second) *lists[which] += line; return it.first->second; };
    for (const Tri& t : tris) {
        f += "f";
        for (const Corner& c : t.c) {
            const int a = index(0, "v " + fmt("%.4f", c.p.x) + " " + fmt("%.4f", c.p.y) + " " + fmt("%.4f", c.p.z) + "\n"), b = index(1, "vt " + fmt("%.5f", c.u) + " " + fmt("%.5f", c.v) + "\n"),
                      n = index(2, "vn " + fmt("%.3f", c.n.x) + " " + fmt("%.3f", c.n.y) + " " + fmt("%.3f", c.n.z) + "\n");
            f += " " + std::to_string(a) + "/" + std::to_string(b) + "/" + std::to_string(n);
        }
        f += "\n";
    }
    return write_text(path, v + vt + vn + f);
}

// The source object's own file with another model, and its draw range
std::string object_xml(std::string s, const std::string& model, int near_m, int far_m) {
    size_t i = s.find("<Model>"), j = s.find("</Model>");
    s.replace(i, j - i, "<Model>" + model);
    if (near_m || far_m) s.insert(s.rfind("</Object>"), "\t<DrawRange near=\"" + std::to_string(near_m) + "\" far=\"" + std::to_string(far_m) + "\"/>\n");
    return s;
}

struct Wanted { const char* name; const char* prefab; };
const Wanted kTrees[] = {
    {"elm_small", "elm_small"}, {"elm_large", "elm_large"}, {"elm_dead", "elm_dead"}, {"fir_tree", "fir_tree"}, {"fir_tree_sparse", "fir_tree_sparse"}, {"fir_tree_capped", "fir_tree_capped"},
    {"fir_dead", "fir_dead"}, {"pine", "temperate/med_dirty_pineneedles"}, {"lugaru_tree", "lugaru_tree"}};
const int kMid = 60, kFar = 180;  // metres: where the fewer leaves, and the far tree, begin

}  // namespace

std::vector<Tree> bake_trees(const std::string& game, const std::string& out, std::string* problem) {
    std::vector<Tree> trees; std::map<std::string, Object> objects;
    auto stop = [&](const std::string& what) { if (problem) *problem = what; return std::vector<Tree>(); };
    for (const Wanted& want : kTrees) {
        std::string s;
        if (!read_text(game + "/Data/Objects/Plants/Trees/prefabs/" + want.prefab + ".xml", &s)) return stop(std::string("no prefab ") + want.prefab);
        std::map<std::string, Group> groups;
        for (size_t i = s.find("<EnvObject "); i != std::string::npos; i = s.find("<EnvObject ", i + 1)) {
            const std::string tag = s.substr(i, s.find('>', i) - i), file = attribute(tag, "type_file");
            if (!objects.count(file)) {
                Object o;
                if (!read_text(game + "/" + file, &o.xml)) return stop("no object " + file);
                o.color = node(o.xml, "ColorMap"); o.shader = node(o.xml, "ShaderName");
                if (!read_obj(game + "/" + node(o.xml, "Model"), &o.mesh)) return stop("no model for " + file);
                objects[file] = o;
            }
            const Object& o = objects[file];
            Group& g = groups[o.color + "|" + o.shader];
            if (g.xml.empty()) { g.xml = o.xml; g.plant = o.shader.compare(0, 5, "plant") == 0; }
            Placed at = {{number(tag, "t0", 0), number(tag, "t1", 0), number(tag, "t2", 0)}, {number(tag, "s0", 1), number(tag, "s1", 1), number(tag, "s2", 1)},
                         {number(tag, "q0", 0), number(tag, "q1", 0), number(tag, "q2", 0), number(tag, "q3", 1)}};
            // (no quaternion: the matrix, as the engine falls back to it; without either, no turn)
            if (tag.find(" q0=") == std::string::npos && tag.find(" r0=") != std::string::npos) {
                at.matrix = true;
                for (int k = 0; k < 16; ++k) at.r[k] = number(tag, ("r" + std::to_string(k)).c_str(), k % 5 == 0 ? 1 : 0);
            }
            double mine = 0;
            for (Tri t : o.mesh.tris) {
                for (Corner& c : t.c) {
                    c.p = at.t + at.turn({c.p.x * at.s.x, c.p.y * at.s.y, c.p.z * at.s.z});
                    c.n = unit(at.turn({c.n.x / at.s.x, c.n.y / at.s.y, c.n.z / at.s.z}));
                }
                t.cluster += g.clusters; mine += area(t); g.tris.push_back(t);
            }
            // (a part turned in its place: its texture's normals stay behind, the shader takes the corners' own)
            g.turned = g.turned || at.turned();
            g.clusters += o.mesh.clusters; g.area += mine;
            const char* rgb[3] = {"color_r", "color_g", "color_b"};
            for (int c = 0; c < 3; ++c) g.tint[c] += mine * number(tag, rgb[c], 1);
        }
        const Group* crown = nullptr; const Group* trunk = nullptr; double wood = 0; Box whole;
        for (auto& g : groups) {
            if (!g.second.turned || g.second.plant) continue;
            std::string& x = g.second.xml;
            const size_t a = x.find("<ShaderName>") + 12, b = x.find("</ShaderName>");
            const std::string was = x.substr(a, b - a);
            x.replace(a, b - a, (was.compare(0, 9, "envobject") == 0 ? was : "envobject #TANGENT") + " #TURNED");
        }
        for (const auto& g : groups) {
            const Group*& k = g.second.plant ? crown : trunk;
            const Box b = box_of(g.second.tris);
            if (!g.second.plant) wood += g.second.area;
            // (the trunk is what reaches lowest, the crown what has most leaf)
            if (!k || (g.second.plant ? g.second.area > k->area : b.lo.y < box_of(k->tris).lo.y)) k = &g.second;
            whole.add(b.lo); whole.add(b.hi);
        }
        if (!trunk || !crown) return stop(std::string("no trunk or crown in ") + want.name);
        const Box tb = box_of(trunk->tris); const double tall = tb.hi.y - tb.lo.y;
        Box foot; double girth = 0;
        for (const Tri& t : trunk->tris) for (const Corner& c : t.c) if (c.p.y < tb.lo.y + tall * 0.04) foot.add(c.p);
        const V3 origin{foot.middle().x, tb.lo.y, foot.middle().z};
        Box breast;
        for (const Tri& t : trunk->tris) for (const Corner& c : t.c) if (c.p.y > tb.lo.y + tall * 0.05 && c.p.y < tb.lo.y + tall * 0.25) breast.add(c.p);
        girth = breast.hi.x > breast.lo.x ? std::min(breast.hi.x - breast.lo.x, breast.hi.z - breast.lo.z) / 2 : 0.3;

        Tree tree; tree.name = want.name; tree.height = whole.hi.y - origin.y; tree.trunk_radius = girth;
        const Box cb = box_of(crown->tris); tree.crown_radius = (cb.hi.x - cb.lo.x + cb.hi.z - cb.lo.z) / 4;
        bool written = true;
        // What global illumination's rays meet in the crown's place, whatever its distance: a fifth of its clusters, solid,
        // each card shrunk to what its picture's leaves cover (they are 14 to 30 % of it), so as much light comes through
        double solid = 0.28; const char* gain = " r=\"1\" g=\"1\" b=\"1\"";
        const std::string picture = node(crown->xml, "ColorMap");
        if (picture.find("evergreen_sapling") != std::string::npos) { solid = 0.14; gain = " r=\"1.45\" g=\"1.75\" b=\"1.35\""; }  // (its picture is dark between the needles)
        else if (picture.find("winter_bush") != std::string::npos) solid = 0.22;
        else if (picture.find("dead_bleached") != std::string::npos) solid = 0.24;
        std::vector<Tri> gi = shrunk(thinner(crown->tris, crown->clusters, std::max(250, (int)crown->tris.size() / 5), 2.2), std::sqrt(solid));
        const V3 gi_middle = box_of(gi).middle();
        for (Tri& t : gi) for (Corner& k : t.c) k.p = k.p - gi_middle;
        written = written && write_obj(out + "/Data/Models/Forest/" + tree.name + "_gi.obj", gi);
        auto with_gi = [&](std::string xml, const V3& c) {
            const V3 d = gi_middle - c;
            xml.insert(xml.rfind("</Object>"), "\t<GiModel x=\"" + fmt("%.4f", d.x) + "\" y=\"" + fmt("%.4f", d.y) + "\" z=\"" + fmt("%.4f", d.z) + "\"" + gain + ">Data/Models/Forest/" + tree.name + "_gi.obj</GiModel>\n");
            return xml;
        };
        auto part = [&](const char* what, const Group& g, std::vector<Tri> tris, int near_m, int far_m) {
            const V3 c = box_of(tris).middle();
            for (Tri& t : tris) for (Corner& k : t.c) k.p = k.p - c;
            const std::string id = tree.name + "_" + what, model = "Data/Models/Forest/" + id + ".obj";
            TreePart p; p.file = "Data/Objects/Forest/" + id + ".xml"; p.near_m = near_m; p.far_m = far_m; p.tris = (int)tris.size();
            p.centre[0] = c.x - origin.x; p.centre[1] = c.y - origin.y; p.centre[2] = c.z - origin.z;
            for (int k = 0; k < 3; ++k) p.tint[k] = g.tint[k] / std::max(g.area, 1e-9);
            written = written && write_obj(out + "/" + model, tris) && write_text(out + "/" + p.file, &g == crown ? with_gi(object_xml(g.xml, model, near_m, far_m), c) : object_xml(g.xml, model, near_m, far_m));
            tree.parts.push_back(p);
        };
        part("trunk", *trunk, trunk->tris, 0, 1000);  // (as far as one sees: crowns on the horizon hung in the air)
        int extra = 0;
        for (const auto& g : groups) if (&g.second != trunk && &g.second != crown && g.second.area > (g.second.plant ? crown->area * 0.1 : wood * 0.1)) part(("more" + std::to_string(++extra)).c_str(), g.second, g.second.tris, 0, kFar);
        std::vector<Tri> leaves = crown->tris; round_light(&leaves, 0.5);
        std::vector<Tri> mid = thinner(crown->tris, crown->clusters, std::max(250, (int)crown->tris.size() / 5), 2.2); round_light(&mid, 0.65);
        std::vector<Tri> away = thinner(crown->tris, crown->clusters, 100, 4.0); round_light(&away, 0.8);
        part("leaves", *crown, leaves, 0, kMid);
        written = written && write_text(out + "/Data/Objects/Forest/" + tree.name + "_leaves_whole.xml", with_gi(object_xml(crown->xml, "Data/Models/Forest/" + tree.name + "_leaves.obj", 0, 0), box_of(leaves).middle()));  // (the same at any distance: an arena's)
        part("leaves_mid", *crown, mid, kMid, kFar); part("far", *crown, away, kFar, 0); part("far_only", *crown, away, 0, 0);
        if (!written) return stop("can't write under " + out);
        trees.push_back(tree);
    }
    return trees;
}

bool write_tree_list(const std::vector<Tree>& trees, const std::string& path) {
    std::string o = "[\n";
    for (size_t i = 0; i < trees.size(); ++i) {
        const Tree& t = trees[i];
        o += " {\"name\": \"" + t.name + "\", \"height\": " + fmt("%.2f", t.height) + ", \"crown_radius\": " + fmt("%.2f", t.crown_radius) + ", \"trunk_radius\": " + fmt("%.2f", t.trunk_radius) + ", \"parts\": [\n";
        for (size_t k = 0; k < t.parts.size(); ++k) {
            const TreePart& p = t.parts[k];
            o += "  {\"file\": \"" + p.file + "\", \"centre\": [" + fmt("%.4f", p.centre[0]) + ", " + fmt("%.4f", p.centre[1]) + ", " + fmt("%.4f", p.centre[2]) + "], \"tint\": [" + fmt("%.3f", p.tint[0]) + ", " +
                 fmt("%.3f", p.tint[1]) + ", " + fmt("%.3f", p.tint[2]) + "], \"near\": " + std::to_string(p.near_m) + ", \"far\": " + std::to_string(p.far_m) + ", \"tris\": " + std::to_string(p.tris) + "}" + (k + 1 < t.parts.size() ? ",\n" : "]}");
        }
        o += i + 1 < trees.size() ? ",\n" : "\n";
    }
    return write_text(path, o + "]\n");
}

}  // namespace mapgen
