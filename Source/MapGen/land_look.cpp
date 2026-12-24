// What grows on a landscape, its season and its light. Chosen apart from the form of the land, so that the same form comes back as
// another place: a wood of firs at noon, a golden broadleaf wood in the evening, a heath under pines.
#include "land.h"
#include <cstring>

namespace land {
static bool is(const Land& l, const char* word) { return std::strstr(forms[l.form], word) != nullptr; }

void dress(Land& l) {
    mapgen::Settings s;
    s.seed = l.seed;
    s.attempt = l.form + 1;
    Random r(s, mapgen::kStreamLook);
    Look& o = l.look;
    const bool fen = is(l, "Fen"), coast = is(l, "oast"), lake = is(l, "ake"), dry = is(l, "lateau") || is(l, "anyon"), ridge = is(l, "idge"), woods = is(l, "oods");

    // The wood
    struct Wood {
        const char* name;
        float fir, pine, dead, old, thick, flowers, ferns, dry;
        Point meadow, leaf, needle;
    };
    static const Wood all[] = {
        {"mixed wood", 0, .32f, 0, .24f, 0, 1, 1, 0, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}},
        {"fir wood", .85f, .12f, .03f, .3f, .13f, .45f, 1.5f, 0, {.92f, .97f, 1}, {.95f, 1, .95f}, {.92f, .97f, .96f}},
        {"broadleaf wood", -.9f, .3f, 0, .3f, .03f, 1.5f, 1.2f, 0, {1.02f, 1.04f, .95f}, {1.06f, 1.07f, .9f}, {1, 1, 1}},
        {"pine heath", .9f, .86f, .04f, .15f, -.16f, .6f, .5f, .55f, {1.2f, 1.02f, .95f}, {1.05f, 1, .85f}, {1.04f, 1.02f, .95f}},
        {"autumn wood", -.35f, .35f, .01f, .27f, 0, .9f, .7f, .3f, {1.04f, 1.01f, .95f}, {1.03f, 1.02f, .92f}, {1, .98f, .9f}},
        {"old wood", .2f, .3f, .22f, .42f, .08f, .5f, 1.6f, .1f, {.95f, .98f, 1}, {.92f, .97f, .9f}, {.92f, .95f, .92f}},
    };
    int odds[] = {20, 18, 18, 14, 16, 14};
    if (fen) odds[2] = 4, odds[3] = 24, odds[5] = 26;
    if (coast || dry) odds[3] = 34, odds[1] = 8;
    if (woods) odds[2] = 26, odds[4] = 24;
    int sum = 0, pick = 0;
    for (int v : odds) sum += v;
    for (int k = r.range(0, sum - 1); k >= odds[pick]; ++pick) k -= odds[pick];
    const Wood& w = all[pick];
    auto near = [&](float v, float by) { return v * roll(r, 1 - by, 1 + by); };
    o.wood = w.name;
    o.fir = w.fir;
    o.pine = w.pine;
    o.dead = w.dead + (fen ? .08f : 0);
    o.old = near(w.old, .3f);
    o.thick = w.thick + roll(r, -.07f, .07f) + (woods ? .34f : is(l, "ountain") || is(l, "owls") ? .12f : coast || fen ? -.04f : 0);
    o.flowers = 1.3f * near(w.flowers, .4f);
    o.ferns = near(w.ferns, .2f);
    o.dry = w.dry + (coast || dry ? .25f : 0);
    const float tone = roll(r, .95f, 1.05f), warm = roll(r, -.05f, .05f);
    o.meadow = {w.meadow.x * tone * (1 + warm), w.meadow.y * tone, w.meadow.z * tone * (1 - warm)};
    o.leaf = w.leaf;
    // (made in the colours of June, whatever the season: it is drawn over them, Source/Weather/season.h)
    static const float years[] = {.62f, 1.25f, 1.6f, 1.95f, 2.5f};
    o.season = pick == 4 ? 2.6f : years[r.range(0, 4)];
    if (pick == 3 && o.season > 1.5f) o.season = 1.9f;  // (the heath: late summer)
    o.needle = w.needle;
    o.rims = coast || dry;

    // The shore
    o.beach = fen ? .05f : coast ? roll(r, .6f, 1) : lake ? roll(r, .15f, .6f) : .5f;
    o.reeds = fen ? 1 : coast ? 0 : lake ? roll(r, .4f, .9f) : .3f;
    o.shoreRocks = fen ? .05f : coast ? 1 : lake ? roll(r, .3f, .8f) : 1;

    // The hour: the sun's height over the trees, the haze, the sky. Its direction turns with the seed
    struct Hour {
        const char* name;
        float up, fog;
        const char* sky;
    };
    static const Hour hours[] = {{"morning", .85f, .95f, "BlueClouds.tga"}, {"noon", 1.9f, .78f, "BlueClouds.tga"}, {"afternoon", 1.1f, .84f, "BlueClouds.tga"}, {"low sun", .58f, 1.08f, "BlueClouds.tga"}};
    const int h = r.range(0, 99);
    const Hour& t = hours[h < 28 ? 0 : h < 52 ? 1 : h < 80 ? 2 : 3];
    const float turn = roll(r, 0, 6.2831853f), up = near(t.up, .1f), all3 = std::sqrt(1 + up * up);
    o.hour = t.name;
    o.sunX = steady::cos(turn) / all3;
    o.sunY = up / all3;
    o.sunZ = steady::sin(turn) / all3;
    o.fog = t.fog + (fen ? .22f : coast || ridge ? -.08f : 0);
    o.sky = t.sky;
}
}  // namespace land
