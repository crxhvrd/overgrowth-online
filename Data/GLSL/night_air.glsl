// Overgrowth Online: the moonlit air as an eye sees it. Computed, it is as blue as the day's, 400000 times dimmer: too dim for an eye to see
// a colour in it, and nearly black between the stars, a little less so at the horizon, where there is more of it.
// `up`: how high it is looked at (1 overhead). (clouds.glsl's cloud_layer does the same)
#ifndef NIGHT_AIR_GLSL
#define NIGHT_AIR_GLSL
vec3 NightAir(vec3 color, float up, float night) {
    vec3 seen = mix(vec3(dot(color, vec3(0.2126, 0.7152, 0.0722))), color, 0.20) * mix(0.17, 0.065, smoothstep(-0.02, 0.35, up));
    return mix(color, seen, night);
}
#endif
