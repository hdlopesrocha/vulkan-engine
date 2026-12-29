#ifndef BOTANICAL_REPRODUCTIVE_GLSL
#define BOTANICAL_REPRODUCTIVE_GLSL

// Shared procedural reproductive-structure shading helpers: flower petal
// pigmentation/translucency, flower-centre pollen detail, fruit skin colour
// gradient/waxiness/spines, seed/nut surface and drying/decay. Pure math on a
// normalized local frame; no photographic textures.

vec3 botanicalFlowerColor(vec3 baseColor, vec3 centerColor, vec2 uv,
                          float petalCount, float translucency,
                          float phaseSeed) {
    float r = length(uv);
    float angle = atan(uv.y, uv.x);
    float petalWave = 0.5 + 0.5 * cos(angle * max(1.0, petalCount) +
                                      phaseSeed * 6.2831853);
    vec3 col = mix(baseColor * 0.86, baseColor, petalWave);
    float centre = 1.0 - smoothstep(0.10, 0.34, r);
    col = mix(col, centerColor, centre);
    float streak = 0.5 + 0.5 * sin(angle * max(1.0, petalCount) * 2.0 +
                                  r * 18.0 + phaseSeed * 13.0);
    col *= 0.92 + 0.12 * streak;
    col = mix(col, col * vec3(1.08, 1.04, 0.96), clamp(translucency, 0.0, 1.0) * 0.35);
    return clamp(col, vec3(0.0), vec3(1.0));
}

vec3 botanicalFruitColor(vec3 green, vec3 ripening, vec3 mature, vec3 decay,
                         float maturity, float drying, float waxiness,
                         vec3 localPos, float seed) {
    float m = clamp(maturity, 0.0, 1.0);
    vec3 col = m < 0.55 ? mix(green, ripening, m / 0.55)
                        : mix(ripening, mature, (m - 0.55) / 0.45);
    float blotch = 0.5 + 0.5 * sin(localPos.x * 13.0 + seed * 7.1) *
                             sin(localPos.y * 11.0 + localPos.z * 9.0);
    col *= 0.90 + 0.16 * blotch;
    float wax = clamp(waxiness, 0.0, 1.0);
    col = mix(col, col * 1.08 + vec3(0.015), wax * 0.35);
    col = mix(col, decay, clamp(drying, 0.0, 1.0) * 0.70);
    return clamp(col, vec3(0.0), vec3(1.0));
}

float botanicalFruitSpine(vec3 localPos, float spiny, float spineLength,
                          float seed) {
    if (spiny < 0.5) return 0.0;
    vec3 cell = floor(localPos * 18.0 + seed);
    float h = fract(sin(dot(cell, vec3(12.9898, 78.233, 37.719))) * 43758.5453);
    float n = abs(sin(localPos.x * 31.0 + seed) *
                  sin(localPos.y * 29.0 + seed * 1.7) *
                  sin(localPos.z * 27.0 + seed * 2.3));
    return smoothstep(0.55, 0.95, n) * (0.4 + 0.6 * h) *
           clamp(spineLength * 120.0, 0.0, 1.0);
}

vec3 botanicalSeedColor(vec3 base, vec3 localPos, float seed, float decay) {
    float grain = 0.5 + 0.5 * sin(localPos.y * 24.0 + seed) *
                              sin(localPos.x * 17.0 + localPos.z * 19.0);
    vec3 col = base * (0.88 + 0.20 * grain);
    col = mix(col, vec3(0.17, 0.13, 0.10), clamp(decay, 0.0, 1.0) * 0.55);
    return clamp(col, vec3(0.0), vec3(1.0));
}

#endif // BOTANICAL_REPRODUCTIVE_GLSL
