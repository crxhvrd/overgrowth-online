// What every landscape must hold before anyone walks in it; throws with the first thing wrong
#include "land.h"
#include <cstdio>
#include <stdexcept>

namespace land {
using std::string;
static void require(bool test, const char* message) {
    if (!test) throw std::runtime_error(message);
}
void check(Land& l, bool talk) {
    auto& r = l.route;
    r.maxSlope = r.length = 0;
    float peak = 0, wood = 0;
    int steep = 0, covered = 0, pieces = 0, rockTris = 0;
    for (int z = -512; z < 512; ++z) {
        for (int x = -512; x < 512; ++x) {
            auto& c = l.cell(x, z);
            if (max(std::abs(x), std::abs(z)) < 500) require(c.bank <= 1 || c.bank > 6 || c.y >= c.water - .01f, "unexpected flooding");
            if (c.bank <= 0)
                for (int j = 0; j < Layers; ++j) require(j == Cattails ? l.masks[j][at(x, z)] == 0 || c.water - c.y < .8f : l.masks[j][at(x, z)] == 0, "detail in river");
            peak = max(peak, c.y - c.low);
            wood += c.forest;
            // One-metre samples on the final heightmap, independent of the
            // wider slope filter used for finding continuous cliff bands.
            float dx = l.cell(min(511, x + 1), z).y - l.cell(max(-512, x - 1), z).y;
            float dz = l.cell(x, min(511, z + 1)).y - l.cell(x, max(-512, z - 1)).y;
            if (dx * dx + dz * dz > 4) {
                ++steep;
                if (c.rock > 0) ++covered;
            }
        }
    }
    require(peak >= 4 && peak <= 195, "relief out of range");
    for (size_t i = 1; i < r.path.size(); ++i) {
        Point a = r.path[i - 1], b = r.path[i];
        float d = len(b.x - a.x, b.z - a.z);
        r.length += d;
        auto& under = l.cell(grid(b.x), grid(b.z));
        if (under.brook > 9) r.maxSlope = max(r.maxSlope, std::abs(b.y - a.y) / d);  // (down a brook's bank and up again: a step)
        else require(std::abs(b.y - a.y) / d < 1, "steep brook across the path");
        require(under.bank > 1 || b.y >= under.water - .36f, "deep ford");
    }
    require(r.length >= 400 && r.length <= 1300 && r.maxSlope <= .27f, "route too steep or wrong length");
    require(r.clearings.size() >= 6 && r.clearings.size() <= 10, "clearings count");
    for (auto& a : r.clearings) {
        Point p = a.centre;
        require(a.radius >= 7.5f && a.radius <= 15, "clearing diameter");
        for (int z = -15; z <= 15; ++z)
            for (int x = -15; x <= 15; ++x)
                if (len(float(x), float(z)) <= a.radius)
                    require(std::abs(l.planned(p.x + x, p.z + z) - p.y) < .025f, "unlevel clearing");
    }
    float nearest = 1e6f;
    for (auto& o : l.objects) {
        auto p = o.foot;
        float pad = o.kind == Tree ? .9f : o.radius;
        if (o.kind >= Stone) {
            ++pieces;
            rockTris += models[o.model].tris;
            float middle = p.y + .5f * o.height;
            require(middle - l.ground(p.x, p.z) <= .5f * o.height, "floating rock");
        }
        if (o.kind == Tree) {
            float embed = l.ground(p.x, p.z) - p.y;
            const float root = l.baked ? trees[o.model].root * o.scale : 0;  // (what draws in again under the widest roots)
            require(embed > .2f + root && embed < (l.baked ? 1.97f : .97f) + root, "tree root off ground");
            for (int i = 40; i < int(r.path.size()) - 40; i += 2) {
                float d = len(p.x - r.path[i].x, p.z - r.path[i].z);
                if (d < nearest) {
                    nearest = d;
                    r.edge = i;
                }
            }
        }
        require(l.cell(grid(p.x), grid(p.z)).bank > -.5f, "object in water");
        for (auto a : r.clearings) require(len(a.centre.x - p.x, a.centre.z - p.z) > pad + a.radius, "blocked clearing");
        for (auto a : r.path) require(sq(a.x - p.x) + sq(a.z - p.z) > sq(pad + 2.5f), "blocked route");
    }
    require(nearest < 20, "missing forest edge");
    int steps = 0, spans = 0;
    for (auto& o : l.props) {
        Point p = o.centre;
        float h = o.scale.y * o.mesh->height;
        require(std::abs(sq(o.qx) + sq(o.qy) + sq(o.qz) + sq(o.qw) - 1) < .0001f &&
                    std::isfinite(p.x + p.y + p.z) && h > 0,
                "invalid prop transform");
        auto bottom = o.local(0, -.5f, 0);
        float x = bottom.x, z = bottom.z;
        if (o.support == Span) {
            ++spans;
            for (float t : {-.41f, .41f}) {
                auto foot = o.local(t, -.5f, 0);
                require(l.ground(foot.x, foot.z) > foot.y, "unsupported log end");
            }
        } else if (o.support == Mounted) {
            require(&o != l.props.data(), "orphaned grave plaque");
            auto post = (&o - 1)->centre;
            require(len(post.x - p.x, post.z - p.z) < .12f && std::abs(p.y - post.y) < .8f, "detached plaque");
        } else {
            auto vertex = o.local(o.mesh->contactX, -.5f, o.mesh->contactZ);
            require(o.support == Tread ? l.height(vertex.x, vertex.z) > vertex.y
                                       : l.ground(vertex.x, vertex.z) > vertex.y && l.ground(x, z) - bottom.y < .45f + 1.2f * h,
                    ("prop off ground: " + string(o.mesh->file) + " height " + std::to_string(h) + ", its foot " + std::to_string(vertex.y - l.ground(vertex.x, vertex.z)) + " and middle " +
                     std::to_string(bottom.y - l.ground(x, z)) + " over it, from water " + std::to_string(l.cell(grid(x), grid(z)).bank) + ", from brook " + std::to_string(l.cell(grid(x), grid(z)).brook)).c_str());
        }
        for (auto a : r.clearings) require(len(a.centre.x - x, a.centre.z - z) > o.radius + a.radius, "prop in clearing");
        if (o.support == Tread) {
            auto& under = l.cell(grid(x), grid(z));
            require(under.trail < 1.5f && under.bank < 2 && p.y + .5f * h - under.water < .17f && p.y + .5f * h - under.water > .04f,
                    "unsafe ford tread");
            ++steps;
        } else {
            if (l.cell(grid(x), grid(z)).trail < o.radius + 5)
                for (auto& q : r.path) require(len(q.x - x, q.z - z) > o.radius + 2.5f, "prop blocks path");
        }
    }
    require(steps >= 3 * int(r.fords.size()), "missing ford stones");
    require(l.brooks.size() <= 6, "brook count");
    int pools = 0;
    float wallUnder = 0, wallOther = 0;
    int wallAt = 0;
    for (auto& b : l.brooks) {
        pools += b.pool >= 0;
        require(b.wet >= 3 && b.wet < int(b.bed.size()), "broken brook");
        for (size_t j = 8; j + 8 < b.line.size(); ++j) {
            auto a = b.line[j - 1], p = b.line[j];
            require(a.y < p.y, "reversed brook");
            {  // no wall under it: three metres to either side the ground is not far below its water
                const float dx = p.x - a.x, dz = p.z - a.z, d = max(.01f, len(dx, dz));
                float low[2];
                for (int k = 0; k < 2; ++k) low[k] = p.y - l.ground(p.x - dz / d * (k ? 3 : -3), p.z + dx / d * (k ? 3 : -3));
                if (l.cell(grid(p.x), grid(p.z)).bank > 6 && max(low[0], low[1]) > wallUnder) {
                    wallUnder = max(low[0], low[1]);
                    wallOther = min(low[0], low[1]);
                    wallAt = int(j);
                }
            }
            const float fall = (b.line[j + 1].y - a.y) / (b.line[j + 1].along - a.along);  // (in a steep one a rock may show)
            require(l.ground(p.x, p.z) < p.y + (fall > 1.1f ? .4f + .12f * fall : -.04f), ("dry brook: " + std::to_string(l.ground(p.x, p.z) - p.y) + " m at step " + std::to_string(j) + " of " + std::to_string(b.line.size()) + ", half " + std::to_string(p.half) + ", fall " + std::to_string((b.line[j + 1].y - a.y) / (b.line[j + 1].along - a.along)) + ", from the path " + std::to_string(l.cell(grid(p.x), grid(p.z)).trail)).c_str());
        }
    }
    // (a brook along a slope has one low side; with both sides low it would run on a wall)
    require(wallUnder < 3.5f && wallOther < 1, ("brook on a wall: the ground beside it is " + std::to_string(wallUnder) + " and " + std::to_string(wallOther) + " m under it, step " + std::to_string(wallAt)).c_str());
    require((!l.structures || l.landmarks.size() >= 1) && l.landmarks.size() <= 11, "landmark count");
    if (talk) std::printf("  %zu brooks, %d pools, %d log crossings, %zu landmarks, %d steps\n", l.brooks.size(), pools, spans, l.landmarks.size(), steps);
    require(pieces <= 4000 && rockTris <= 1500000, "rock budget exceeded");
    if (talk) std::printf("%llu %s | relief %.1fm, forest %.1f%%, path %.1fm, grade %.2f%%, %zu clearings\n",
                l.seed, forms[l.form], peak, wood * 100 / (N * N), r.length, r.maxSlope * 100, r.clearings.size());
    if (talk) std::printf("  %d rocks, %d rock tris, steep ground covered %d/%d (%.1f%% estimated)\n",
                          pieces, rockTris, covered, steep, 100.f * covered / max(1, steep));
}
}  // namespace land
