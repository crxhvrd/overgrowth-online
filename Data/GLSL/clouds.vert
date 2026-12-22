#version 150
#extension GL_ARB_shading_language_420pack : enable
// Overgrowth Online: the live sky (clouds.frag)
#if defined(CUBE)

uniform mat4 mvp_mat;
in vec3 vert_coord;
in vec2 tex_coord;
out vec3 direction;

void main() {
    gl_Position = mvp_mat * vec4(vert_coord, 1.0);
    direction = vert_coord;
}

#elif defined(GATHER) || defined(LAY)

in vec2 vert_attrib;

void main() {
    gl_Position = vec4(vert_attrib * 2.0 - 1.0, 0.5, 1.0);
}

#else

uniform vec3 sun_dir;
uniform vec3 star;
uniform vec2 star_power;
#include "natural_sky.glsl"

in vec2 vert_attrib;
flat out vec3 sun_light;  // (at the clouds: the same for the whole sky)
flat out vec3 sky_light;

void main() {
    gl_Position = vec4(vert_attrib * 2.0 - 1.0, 0.5, 1.0);
    // (cloud_lights, clouds.glsl)
    vec3 through;
    sun_light = sky_beam(normalize(sun_dir), normalize(star), star_power.x, star_power.y);
    sky_light = sky_both(vec3(0.0, 1.0, 0.0), normalize(star), star_power.x, star_power.y, 1e9, through);
}

#endif
