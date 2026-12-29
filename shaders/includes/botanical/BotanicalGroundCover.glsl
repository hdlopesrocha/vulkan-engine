#ifndef BOTANICAL_GROUND_COVER_GLSL
#define BOTANICAL_GROUND_COVER_GLSL

// Shared procedural ground-cover shading helpers: grass blade gradient,
// fern pinna/rachis shading, moss/lichen micro-relief, wildflower petal/
// centre colour, dry/senescence transition, soil-contact staining and
// organic litter tinting. Pure math/noise; no photographic textures.

vec3 botanicalGrassBladeColor(float t, float dryness, vec3 green, vec3 dry,
                              float seed) {
    float stripe = 0.5 + 0.5 * sin(t * 18.0 + seed * 6.28);
    vec3 base = mix(green * (0.82 + 0.18 * stripe), dry, clamp(dryness, 0.0, 1.0));
    base = mix(base * vec3(0.82, 0.86, 0.72), base, smoothstep(0.0, 0.45, t));
    return clamp(base, vec3(0.0), vec3(1.0));
}

vec3 botanicalFernFrondColor(vec2 uv, float dryness, vec3 green, vec3 dry,
                             float seed) {
    float pinnae = abs(sin(uv.y * 48.0 + seed * 3.0));
    float rachis = exp(-abs(uv.x) * 22.0);
    float leafMask = smoothstep(0.25, 0.65, pinnae * (1.0 - abs(uv.x) * 0.8));
    vec3 leaf = mix(green * (0.75 + 0.25 * pinnae), dry,
                    clamp(dryness, 0.0, 1.0) * 0.85);
    vec3 stem = mix(vec3(0.25, 0.34, 0.12), dry * 0.7, dryness * 0.6);
    return clamp(mix(stem, leaf, leafMask * (1.0 - rachis * 0.6)), vec3(0.0),
                 vec3(1.0));
}

vec3 botanicalMossLichenColor(vec2 uv, float moisture, vec3 moss, vec3 lichen,
                              float seed) {
    float cell = 0.5 + 0.5 * sin(uv.x * 31.0 + seed) * sin(uv.y * 27.0 - seed);
    float flake = 0.5 + 0.5 * sin((uv.x + uv.y) * 19.0 + cell * 4.0);
    vec3 dryMoss = moss * vec3(0.75, 0.72, 0.58);
    vec3 col = mix(dryMoss, moss, clamp(moisture, 0.0, 1.0));
    col = mix(col, lichen, smoothstep(0.72, 0.92, flake) * 0.65);
    return clamp(col * (0.85 + 0.15 * cell), vec3(0.0), vec3(1.0));
}

vec3 botanicalWildflowerColor(vec3 petal, vec3 centre, vec2 uv, float petals,
                              float visibility, float seed) {
    float r = length(uv);
    float a = atan(uv.y, uv.x);
    float p = 0.5 + 0.5 * cos(a * max(1.0, petals) + seed * 6.2831853);
    vec3 col = mix(petal * 0.85, petal, p);
    col = mix(col, centre, 1.0 - smoothstep(0.08, 0.30, r));
    return clamp(col, vec3(0.0), vec3(1.0)) * clamp(visibility, 0.0, 1.0);
}

vec3 botanicalLitterColor(vec3 base, float decay, vec2 uv, float seed) {
    float veins = 0.5 + 0.5 * sin(uv.x * 24.0 + seed) * sin(uv.y * 11.0);
    vec3 brown = vec3(0.30, 0.22, 0.12);
    vec3 col = mix(base, brown, clamp(decay, 0.0, 1.0) * 0.75);
    col *= 0.88 + 0.14 * veins;
    return clamp(col, vec3(0.0), vec3(1.0));
}

#endif // BOTANICAL_GROUND_COVER_GLSL
