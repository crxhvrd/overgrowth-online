// Overgrowth Online: the live sky's map (Source/Graphics/clouds.cpp): the half of the sky above the horizon folded into a square,
// straight up in its middle, the horizon along its sides
vec3 dome_direction(vec2 uv) {
    vec2 e = uv * 2.0 - 1.0, p = vec2(e.x + e.y, e.x - e.y) * 0.5;
    return normalize(vec3(p.x, max(1.0 - abs(p.x) - abs(p.y), 0.0), p.y));
}

vec2 dome_uv(vec3 d) {
    vec2 p = d.xz / max(abs(d.x) + abs(d.y) + abs(d.z), 1e-5);
    return vec2(p.x + p.y, p.x - p.y) * 0.5 + 0.5;
}

// Where in a map drawn earlier what is now seen along `d` was: `moved` is how far the wind has carried the clouds since, less
// how far the camera has gone (metres), `height` the clouds' over the eye
vec3 dome_then(vec3 d, vec3 moved, float height) {
    float up = max(d.y, 0.0), flat_part = (1.0 - up * up) / 6360e3;
    float far = 2.0 * height / (sqrt(up * up + 2.0 * flat_part * height) + up);
    vec3 at = d - moved / max(far, 100.0);
    return normalize(vec3(at.x, max(at.y, 0.0), at.z));
}
