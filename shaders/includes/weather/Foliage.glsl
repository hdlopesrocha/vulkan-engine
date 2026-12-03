#ifndef WEATHER_FOLIAGE_GLSL
#define WEATHER_FOLIAGE_GLSL

// Seasonal foliage tint shared by grass blades/impostors, tree impostors and
// solid foliage materials. The target colour replaces the albedo hue while
// keeping the original luminance, so a green grass texture turns amber in
// autumn without becoming flat orange paint.
//
// Requires: the scene UBO declared as `ubo` (UniformObject, binding 0).
vec3 applyFoliageTint(vec3 albedo, float weight) {
    float strength = clamp(ubo.foliageTintStrength, 0.0f, 1.0f) *
                     clamp(weight, 0.0f, 1.0f);
    if (strength <= 0.0) return albedo;
    float luma = dot(albedo, vec3(0.2126f, 0.7152f, 0.0722f));
    vec3 seasonal = max(ubo.foliageTint, vec3(0.0f)) * (0.35f + 1.25f * luma);
    return mix(albedo, seasonal, strength);
}

#endif // WEATHER_FOLIAGE_GLSL
