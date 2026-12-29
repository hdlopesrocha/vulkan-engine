#ifndef FOLIAGE_WIND_GLSL
#define FOLIAGE_WIND_GLSL

#include "../botanical/BotanicalWind.glsl"

// Leaf-card wind helpers. The motion is deliberately small and stable:
//   - branch sway translates a whole card downwind, scaled by its stiffness
//     (the builder lowers stiffness toward the crown);
//   - flutter bends the card corners in/out of its own plane, so the leaf
//     catches light from both faces.
// Strength 0 freezes both terms. Time is seconds.
const float FOLIAGE_TWO_PI = 6.28318530718;

vec3 foliageSafeNormalize(vec3 value, vec3 fallback) {
    const float lengthSquared = dot(value, value);
    return lengthSquared > 1e-10 ? value * inversesqrt(lengthSquared) : fallback;
}

vec3 foliageWindDirection(float x, float z) {
    return foliageSafeNormalize(vec3(x, 0.0, z), vec3(1.0, 0.0, 0.0));
}

vec3 foliageSwayOffset(float size, float stiffness, float phase, float time,
                       vec3 windDirection, float strength, float branchSway) {
    const float floppiness = clamp(1.0 - stiffness, 0.0, 1.0);
    const float gust = 0.65 + 0.35 * sin(time * 0.70 + phase * 0.37);
    return windDirection * (size * branchSway * floppiness * strength * gust);
}

vec3 foliageFlutterOffset(vec2 quad, float size, float stiffness, float phase,
                          float time, float frequency, float amplitude,
                          float strength, vec3 windDirection,
                          vec3 axisX, vec3 axisY, vec3 axisZ) {
    const float flutterScale = mix(0.45, 1.0, clamp(1.0 - stiffness, 0.0, 1.0));
    const float wave = sin(time * frequency + phase + quad.x * 1.7 + quad.y * 0.9);
    const float wave2 = cos(time * frequency * 1.37 + phase * 1.21 + quad.y * 2.1);
    const float edge = 0.35 + 0.65 * abs(quad.x);
    const vec3 normalBend = axisZ * (wave * 0.55);
    const vec3 windBend = windDirection * (wave2 * 0.18);
    const vec3 lift = axisY * (wave2 * 0.10);
    return (normalBend + windBend + lift) *
           (size * amplitude * strength * flutterScale * edge);
}

#endif // FOLIAGE_WIND_GLSL
