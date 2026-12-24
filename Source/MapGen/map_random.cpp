#include "mapgen.h"

namespace mapgen {

static uint64_t mix(uint64_t v) {  // splitmix64
    v += 0x9E3779B97F4A7C15ull;
    v = (v ^ (v >> 30)) * 0xBF58476D1CE4E5B9ull;
    v = (v ^ (v >> 27)) * 0x94D049BB133111EBull;
    return v ^ (v >> 31);
}

Random::Random(const Settings& s, uint32_t stream) {
    uint64_t k = mix(s.seed);
    k = mix(k ^ (uint64_t)(uint32_t)s.attempt);
    k = mix(k ^ ((uint64_t)(uint32_t)s.fighters << 8 | (uint64_t)(uint32_t)s.sides << 4 | (uint64_t)(s.duel ? 1 : 0)));
    inc_ = ((uint64_t)stream << 1) | 1u;
    state_ = 0;
    next();
    state_ += k;
    next();
}

uint32_t Random::next() {
    uint64_t old = state_;
    state_ = old * 6364136223846793005ull + inc_;
    uint32_t x = (uint32_t)(((old >> 18u) ^ old) >> 27u), r = (uint32_t)(old >> 59u);
    return (x >> r) | (x << ((32u - r) & 31u));
}

int Random::range(int lo, int hi) {
    if (hi <= lo) return lo;
    uint32_t n = (uint32_t)(hi - lo) + 1u, limit = (0u - n) % n, r;
    do r = next(); while (r < limit);
    return lo + (int)(r % n);
}

bool Random::chance(int percent) { return range(0, 99) < percent; }

uint64_t digest(const Layout& l) {
    uint64_t h = 1469598103934665603ull;
    auto add = [&h](int64_t v) { for (int i = 0; i < 8; ++i) { h ^= (uint8_t)((uint64_t)v >> (8 * i)); h *= 1099511628211ull; } };
    add((int64_t)l.settings.seed); add(l.settings.attempt); add(l.settings.fighters); add(l.settings.sides); add(l.settings.duel); add(l.radius);
    for (int32_t v : l.height) add(v);
    for (uint8_t v : l.ground) add(v);
    for (int32_t v : l.rim) add(v);
    for (const Solid& s : l.solids) { add(s.kind); add(s.x); add(s.y); add(s.z); add(s.yaw_deg); add(s.half_w); add(s.half_d); add(s.height); }
    for (const Start& s : l.starts) { add(s.x); add(s.y); add(s.z); add(s.yaw_deg); }
    for (const Start& s : l.inner) { add(s.x); add(s.y); add(s.z); add(s.yaw_deg); }
    for (const Start& s : l.duel) { add(s.x); add(s.y); add(s.z); add(s.yaw_deg); }
    add(l.centre_x); add(l.centre_y); add(l.centre_z);
    return h;
}

}  // namespace mapgen
