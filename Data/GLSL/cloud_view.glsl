// Overgrowth Online: the camera as the clouds' passes have it (Source/Graphics/clouds.cpp): its axes, right and up as long as the
// picture is wide and high a metre ahead, without the frame's jitter; and last frame's
uniform vec3 view_right;
uniform vec3 view_up;
uniform vec3 view_forward;
uniform vec3 was_right;    // (over those lengths squared: a dot product gives the place in the picture)
uniform vec3 was_up;
uniform vec3 was_forward;
uniform vec3 view_moved;   // how far the camera has gone past the clouds since, metres (the wind's way taken off)

// Along the pixel at `uv`, a metre ahead: not normalized
vec3 view_ray(vec2 uv) {
    return view_forward + view_right * (uv.x * 2.0 - 1.0) + view_up * (uv.y * 2.0 - 1.0);
}

// Where in last frame's picture a piece of cloud was that is now at `v` from the camera; z: ahead of it at all
vec3 view_was(vec3 v) {
    v += view_moved;
    float ahead = dot(v, was_forward);
    return vec3(vec2(dot(v, was_right), dot(v, was_up)) / max(ahead, 1e-3) * 0.5 + 0.5, ahead);
}
