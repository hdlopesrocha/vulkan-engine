#ifndef WEATHER_LIGHTNING_GLSL
#define WEATHER_LIGHTNING_GLSL

// Shared lightning illumination helpers. Requires SceneBindings.glsl (sky
// UBO) before inclusion. All helpers early-out at zero when no strike is
// active, preserving legacy shading exactly.

float lightningFlashAmount() {
    return clamp(sky.lightningColorFlash.w, 0.0, 4.0);
}

vec3 lightningFlashColor() {
    return max(sky.lightningColorFlash.rgb, vec3(0.0));
}

// Normalized sky direction toward the active strike (treated as a distant
// directional source for environmental illumination).
vec3 lightningDirection() {
    vec3 d = sky.lightningDirectionDistance.xyz;
    float l = length(d);
    return l > 1e-5 ? d / l : vec3(0.0, 1.0, 0.0);
}

// Environment/reflection radiance along a mirror direction: global flash lift
// plus a stronger highlight when looking toward the bolt.
vec3 lightningSkyRadiance(vec3 dir) {
    float flash = lightningFlashAmount();
    if (flash <= 0.001) return vec3(0.0);
    vec3 L = lightningDirection();
    vec3 n = normalize(dir);
    float align = pow(max(dot(n, L), 0.0), 8.0);
    return lightningFlashColor() * flash * (0.18 + 0.85 * align);
}

// Directional diffuse + specular illumination of a solid surface.
vec3 lightningSurfaceLighting(vec3 N, vec3 V, vec3 albedo, float specPower) {
    float flash = lightningFlashAmount();
    if (flash <= 0.001) return vec3(0.0);
    vec3 L = lightningDirection();
    vec3 n = normalize(N);
    float ndl = max(dot(n, L), 0.0);
    vec3 H = normalize(L + normalize(V));
    float spec = pow(max(dot(n, H), 0.0), max(specPower, 2.0));
    vec3 col = lightningFlashColor() * flash;
    return col * (albedo * (0.16 + 0.95 * ndl) + vec3(0.35 * spec));
}

// Specular highlight on water/puddle surfaces (broadened by roughness).
vec3 lightningWaterSpecular(vec3 N, vec3 V, float roughness) {
    float flash = lightningFlashAmount();
    if (flash <= 0.001) return vec3(0.0);
    vec3 L = lightningDirection();
    vec3 n = normalize(N);
    vec3 H = normalize(L + normalize(V));
    float power = mix(180.0, 24.0, clamp(roughness, 0.0, 1.0));
    float spec = pow(max(dot(n, H), 0.0), power);
    float ndl = max(dot(n, L), 0.0);
    return lightningFlashColor() * flash * spec * (0.25 + 0.75 * ndl);
}

#endif // WEATHER_LIGHTNING_GLSL
