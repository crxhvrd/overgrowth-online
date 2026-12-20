#version 150
#extension GL_ARB_shading_language_420pack : enable
uniform vec3 sun_dir;
uniform float sky_seed;

#include "natural_sky.glsl"

in vec3 direction;

#pragma bind_out_color
out vec4 out_color;

void main() {
    out_color = vec4(natural_sky(normalize(direction), normalize(sun_dir), sky_seed), 1.0);
}
