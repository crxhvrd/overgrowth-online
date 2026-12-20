// Software contact sheet. March one vertical slice of terrain per column, then
// depth-test clumps of foliage, trunks and individual near blades against it.
#include "land.h"
#include "map_png.h"
#include <stdexcept>
namespace land {
namespace {
struct RGB {
    float r, g, b;
    RGB operator*(float k) const { return {r * k, g * k, b * k}; }
    RGB operator+(RGB c) const { return {r + c.r, g + c.g, b + c.b}; }
};
RGB blend(RGB a, RGB b, float t) { return a * (1 - t) + b * t; }
constexpr int W = 672, V = 378, S = 2 * V, Width = W * 2 + S + 6;
constexpr float focal = W * .627f;
struct Sheet {
    vector<uint8_t> bytes = vector<uint8_t>(Width * (S + 3) * 3, 26);
    void put(int x, int y, RGB c) {
        int n = 3 * (y * Width + x);
        bytes[n] = uint8_t(std::clamp(c.r, 0.f, 255.f));
        bytes[n + 1] = uint8_t(std::clamp(c.g, 0.f, 255.f));
        bytes[n + 2] = uint8_t(std::clamp(c.b, 0.f, 255.f));
    }
};
struct Light {
    vector<float> shadow;
    explicit Light(const Land& l) : shadow(N * N, -200) {
        for (int i = 0; i < N * N; ++i)
            if (l.cells[i].rock > 0) shadow[i] = l.cells[i].y + l.cells[i].rock;
        for (auto& o : l.objects) {
            if (o.kind >= Stone) continue;
            int r = int(o.radius);
            for (int z = max(-512, grid(o.foot.z) - r); z <= min(511, grid(o.foot.z) + r); ++z)
                for (int x = max(-512, grid(o.foot.x) - r); x <= min(511, grid(o.foot.x) + r); ++x) {
                    float q = 1 - (sq(o.foot.x - x) + sq(o.foot.z - z)) / sq(o.radius);
                    if (q <= 0) continue;
                    float& s = shadow[at(x, z)];
                    s = max(s, o.foot.y + o.height * (.6f + .4f * std::sqrt(q)));
                }
        }
        for (int z = 510; z >= -512; --z)
            for (int x = 510; x >= -512; --x) {
                int k = at(x + 1, z + 1), i = at(x, z);
                shadow[i] = max(shadow[i], max(l.cells[k].y, shadow[k]) - 1.47f);
            }
    }
};

struct Scene {
    Sheet& sheet;
    const Land& l;
    const Light& sun;
    int left, top;
    Point eye;
    float dx, dz, horizon;
    vector<float> depth = vector<float>(W * V, 1.e7f);
    Random rng;
    Scene(Sheet& s, const Land& land, const Light& light, int n, Point p, float x, float z, float sky)
        : sheet(s),
          l(land),
          sun(light),
          left(n % 2 * (W + 3)),
          top(n / 2 * (V + 3)),
          eye(p),
          dx(x / len(x, z)),
          dz(z / len(x, z)),
          horizon(sky * V),
          rng({land.seed}, 80 + n) {}
    void draw(int x, int y, float d, RGB col) {
        if (x < 0 || x >= W || y < 0 || y >= V || depth[x + y * W] <= d) return;
        depth[x + y * W] = d;
        float fog = 1 - 1 / sq(1 + .00054f * d);
        sheet.put(left + x, top + y, blend(col, {176, 198, 222}, fog));
    }
    void ground() {
        auto surface = [&](int x, int z) {
            const auto& c = l.cell(x, z);
            return c.y + c.rock;
        };
        for (int u = 0; u < W; ++u) {
            float across = (u - W * .5f) / focal;
            float vx = dx - dz * across, vz = dz + dx * across;
            int bottom = V - 1;
            for (float d = .6f; bottom >= 0 && d < 1500; d += min(1.1f, .048f + .004f * d)) {
                float x = eye.x + d * vx, z = eye.z + d * vz;
                if (x < -511 || x >= 510 || z < -511 || z >= 510) {
                    if (l.sea)
                        for (; bottom >= max(0, int(horizon)); --bottom) {
                            float reach = eye.y * focal / max(1.f, bottom - horizon);
                            draw(u, bottom, max(d, reach), {94, 144, 171});
                        }
                    break;
                }
                int X = grid(x), Z = grid(z), i = at(X, Z);
                bool face = l.cells[i].rock > 0;
                float y = l.height(x, z);
                if (face) {
                    int ix = int(x + H) - H, iz = int(z + H) - H;
                    y = mix(mix(surface(ix, iz), surface(ix + 1, iz), x - ix), mix(surface(ix, iz + 1), surface(ix + 1, iz + 1), x - ix),
                            z - iz);
                }
                bool water = l.cells[i].bank < 0 || l.cells[i].brook < 0;
                if (water) y = max(y, l.cells[i].water);
                int v = int(horizon - focal * (y - eye.y) / d);
                if (v > bottom) continue;
                float a = (surface(X + 1, Z) - surface(X - 1, Z)) * .5f;
                float b = (surface(X, Z + 1) - surface(X, Z - 1)) * .5f;
                float light = sat((.72f - .48f * a - .50f * b) / std::sqrt(1 + a * a + b * b));
                float shade = 1 - smooth(.15f, 2, sun.shadow[i] - y);
                const uint8_t* c = &l.colour[i * 3];
                RGB col = {c[0] * .88f, c[1] * .98f, c[2] * .85f};
                if (face) col = RGB{124, 119, 110};
                col = col * (.42f + light * shade * .84f + roll(rng, -.07f, .07f));
                if (water) {
                    float wave = noise(x, z * 4, 1.3f, l.key);
                    col = blend({42, 98, 128}, {146, 189, 214}, sat(.18f + wave * .15f + .32f * shade - .85f * (eye.y - y) / d));
                    col = col * roll(rng, .78f, 1.13f);
                }
                for (; bottom >= max(0, v); --bottom) {
                    RGB pixel = col;
                    if (face) {
                        float bed = eye.y + (horizon - bottom) * d / focal - x * l.dip;
                        pixel = col * (1 + .17f * noise(x + z, bed * 10, 13, l.key + 76) + roll(rng, -.065f, .065f));
                    }
                    draw(u, bottom, d, pixel);
                }
                if (d < 74 && !water && rng.range(0, 370) < l.masks[Grass][i]) {
                    float tall = l.masks[Tall][i] / 255.f;
                    float h = (.22f + .42f * tall) * roll(rng, .2f, 1.1f) * focal / d;
                    RGB blade = col * roll(rng, .38f, 1.07f);
                    int lean = int(h * roll(rng, -.44f, .53f));
                    for (int j = 0; j < h; ++j) draw(u + int(lean * sq(j / h)), v - j, d - .01f, blade * (.72f + .39f * j / h));
                    int chance = rng.range(0, 730);
                    if (chance < max({l.masks[Seed][i], l.masks[Bloom][i], l.masks[Yellow][i], l.masks[White][i], l.masks[Pink][i]})) {
                        RGB bud = l.masks[Bloom][i]   ? RGB{150, 160, 244}
                                  : l.masks[White][i] ? RGB{246, 242, 220}
                                  : l.masks[Pink][i]  ? RGB{230, 139, 172}
                                                      : RGB{244, 211, 108};
                        int t = v - int(h) - 1;
                        draw(u + lean, t, d - .02f, bud);
                        if (d < 11) draw(u + lean + 1, t, d - .02f, bud * .86f);
                    }
                }
            }
            for (int v = 0; v <= bottom; ++v) {
                float t = sat((horizon - v) / 235);
                float a = across / (.35f + t), b = 1 / (.35f + t);
                float cloud = noise(a, b, .47f, 19) + .46f * noise(a, b, .15f, 21) + .2f * noise(a, b, .047f, 24);
                RGB sky = blend({217, 230, 241}, {86, 147, 206}, t);
                sheet.put(left + u, top + v, blend(sky, {250, 249, 245}, .8f * smooth(.1f, .72f, cloud) * smooth(0, .23f, t)));
            }
        }
    }
    void oval(float sx, float sy, float w, float h, float d, RGB col, float rough) {
        if (w <= 0 || h <= 0) return;
        for (int y = max(0, int(sy - h)); y <= min(V - 1, int(sy + h)); ++y) {
            float b = (sy - y) / h;
            for (int x = max(0, int(sx - w)); x <= min(W - 1, int(sx + w)); ++x) {
                float a = (x - sx) / w, q = 1 - a * a - b * b;
                if (q < 0 || depth[y * W + x] < d - w * d / focal) continue;
                float normal = std::sqrt(q);
                float lit = sat(.72f * b + .49f * ((dx - dz) * a - (dx + dz) * normal));
                float grain = roll(rng, -1, 1) * rough;
                if (q < grain * .32f) continue;
                draw(x, y, d - (normal + grain * .12f) * w * d / focal, col * (.51f + lit * .71f + normal * .14f + grain));
            }
        }
    }
    void plants() {
        for (auto& o : l.objects) {
            if (o.kind >= Stone) continue;
            float a = o.foot.x - eye.x, b = o.foot.z - eye.z;
            float d = dx * a + dz * b;
            if (d < 1) continue;
            float m = focal / d, x = W * .5f + (dx * b - dz * a) * m, w = o.radius * m;
            if (x < -w || x > W + w) continue;
            float y = horizon - (o.foot.y - eye.y) * m, h = o.height * m;
            if (y < 0 || y - h > V) continue;
            bool tree = o.kind == Tree;
            bool fir = tree && (l.baked ? o.model >= 3 : o.model == 2);
            if (tree) oval(x, y - .31f * h, w * .048f, .4f * h, d, {87, 68, 48}, .03f);
            float tint = o.tint * roll(rng, .85f, 1.19f);
            RGB col = (fir ? RGB{50, 89, 66} : tree ? RGB{72, 111, 49} : RGB{102, 137, 61}) * tint;
            float centre = y - h * (tree ? .64f : .53f), radius = h * (tree ? .36f : .47f);
            oval(x, centre, w * .80f, radius * .88f, d, col, .18f);
            int count = w < 3 ? 3 : w < 12 ? 9 : 22;
            for (int i = 0; i < count; ++i) {
                float u = roll(rng, -.71f, .71f), v = roll(rng, -.68f, .68f);
                if (u * u + v * v > .6f) continue;
                if (fir) u *= .7f + .43f * v;
                float r = min(roll(rng, .25f, .54f), 1 - max(std::abs(u), std::abs(v)));
                oval(x + w * u, centre + radius * v, w * r, radius * r, d - o.radius * roll(rng, .1f, .66f), col * (.98f - .33f * v), .22f);
            }
        }
    }
    void render() {
        ground();
        plants();
    }
};
void plan(Sheet& sheet, const Land& l, const Light& light) {
    for (int v = 0; v < S + 3; ++v)
        for (int u = 0; u < S; ++u) {
            int x = u * N / S - H, z = 511 - v * N / (S + 3), i = at(x, z);
            auto& c = l.cells[i];
            float rel = sat(c.y / 107);
            float slope = (l.cell(min(511, x + 1), min(511, z + 1)).y - l.cell(max(-512, x - 1), max(-512, z - 1)).y) * .5f;
            RGB land = blend({160, 188, 103}, {218, 205, 158}, rel);
            land = blend(land, {150, 139, 127}, c.rock > 0 ? 1.f : c.stone);
            land = blend(land, blend({38, 84, 56}, {92, 134, 76}, rel), c.forest * .45f);
            land = land * (1 - .27f * std::clamp(slope, -1.f, 1.f) - .14f * smooth(0, 16, light.shadow[i] - c.y));
            float band = c.y + 140;
            if (band - int(band / 10) * 10 < min(1.f, c.slope * 1.7f)) land = land * .83f;
            if (c.bank < 0 || c.brook < .55f) land = blend({75, 182, 201}, {35, 111, 162}, smooth(0, 31, -c.bank));
            if (c.trail < 3.1f) land = {91, 57, 26};
            if (c.trail < 1.8f) land = {255, 171, 55};
            if (std::abs(c.opening) < 1.55f) land = {255, 248, 211};
            for (int k : {0, l.route.high, int(l.route.path.size()) - 1}) {
                auto p = l.route.path[k];
                float d = len(p.x - x, p.z - z);
                if (d < 7) land = d > 4 ? RGB{255, 249, 223} : k == 0 ? RGB{241, 100, 40} : RGB{33, 57, 67};
            }
            sheet.put(2 * W + 6 + u, v, land);
        }
}
}  // namespace
void view(const Land& l, const std::string& file) {
    Sheet sheet;
    Light light(l);
    auto walk = [&](int i) {
        auto p = l.route.path[i];
        p.y += 1.68f;
        return p;
    };
    auto& r = l.route;
    int count = int(r.path.size());
    auto toward = [&](int panel, Point a, Point b, float level) {
        Scene(sheet, l, light, panel, a, b.x - a.x + .001f, b.z - a.z, level).render();
    };
    auto feature = [&](Point eye, bool water) {
        float best = -1e9f;
        Point dest{};
        for (int z = -365; z <= 365; z += 5)
            for (int x = -365; x <= 365; x += 5) {
                auto& c = l.cell(x, z);
                float d = len(eye.x - x, eye.z - z);
                if (d < 29) continue;
                float score = water ? -d + min(60.f, -c.bank * 3) : c.y - .085f * d;
                if (score > best) {
                    best = score;
                    dest = {float(x), c.y, float(z)};
                }
            }
        return dest;
    };
    bool wet = l.form == 0 || l.form == 1 || l.form == 6 || l.form == 7 || l.sea;
    auto a = walk(0), b = walk(r.high);
    auto c = walk(r.fords.empty() ? count / 2 : max(0, r.fords[0].at - 16));
    toward(0, a, feature(a, wet), l.form == 3 ? .65f : .44f);
    if (l.sea) {
        auto dest = feature(b, true), along = walk(min(count - 1, r.high + 80));
        if (r.high > count - 50) along = walk(r.high - 80);
        dest.x += along.x - b.x;
        dest.z += along.z - b.z;
        toward(1, b, dest, .36f);
    } else
        toward(1, b, feature(b, false), .43f);
    toward(2, c, l.sea || l.form == 6 ? feature(c, true) : r.fords.empty() ? walk(count / 2 + 57) : walk(r.fords[0].at), .45f);
    toward(3, {115, 235, -285}, {0, 0, 0}, -.265f);
    plan(sheet, l, light);
    if (!mapgen::write_png(file, Width, S + 3, 3, 8, sheet.bytes)) throw std::runtime_error("preview write failed");
}
void overview(const Land& l, uint8_t* out, int stride, int size) {
    Sheet sheet;
    Light light(l);
    plan(sheet, l, light);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            auto src = sheet.bytes.data() + 3 * ((y * S / size) * Width + 2 * W + 6 + x * S / size);
            std::copy_n(src, 3, out + 3 * (y * stride + x));
        }
}
}  // namespace land
