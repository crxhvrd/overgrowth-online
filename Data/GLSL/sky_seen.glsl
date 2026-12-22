// Overgrowth Online: the day's sky as it is seen (not as it lights clouds and land), after two photographs of clear summer days: white with a
// breath of blue at the horizon, a full blue a hand above it, deep blue overhead (sRGB 200 229 249, 83 164 243, 20 78 188). The computed
// colour about squared and darker upward: white light around the sun stays white. docs_photoreal_notes.md
// `high`: how high it is looked at (1 overhead), `up`: the sun's height
#ifndef SKY_SEEN_GLSL
#define SKY_SEEN_GLSL
vec3 sky_seen(vec3 light, float high, float up) {
    const vec3 kLuma = vec3(0.2126, 0.7152, 0.0722);
    float day = smoothstep(0.02, 0.30, up), l = dot(light, kLuma);
    if (day <= 0.0 || l <= 0.0) return light;
    high = max(high, 0.0);
    vec3 c = pow(max(light / l, vec3(0.0001)), vec3(1.92, 1.92, mix(1.03, 2.16, smoothstep(0.10, 0.50, high))));
    c *= mix(vec3(1.0), vec3(0.665, 1.03, 1.30), exp(-7.6 * high));
    c *= l * (0.794 - 0.172 * smoothstep(0.15, 0.55, high) - 0.082 * smoothstep(0.55, 1.0, high)) / dot(c, kLuma);
    return mix(light, c, day);
}

// The same for a picture with clouds in it: only what is blue
vec3 sky_seen_among(vec3 light, float high, float up) {
    float l = max(dot(light, vec3(0.2126, 0.7152, 0.0722)), 0.000001);
    return mix(light, sky_seen(light, high, up), smoothstep(0.10, 0.45, light.b / l - 1.0));
}
#endif
