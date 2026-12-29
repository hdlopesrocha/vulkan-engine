#ifndef BOTANICAL_CANOPY_GLSL
#define BOTANICAL_CANOPY_GLSL

// Procedural far-canopy / aggregated forest shading helpers. Preserves
// species identity/colour variation, density-conserving opacity and
// cross-fade transparency across LOD transitions; no photographic atlases.

vec3 botanicalCanopyShade(vec3 dominantColor, vec3 seasonalColor, vec3 localDir,
                          float canopyDensity, float coniferWeight,
                          float seasonTint, float seed) {
    vec3 d = normalize(localDir);
    float clump = 0.5 + 0.5 * sin(d.x * 5.3 + seed * 4.1) *
                             sin(d.y * 6.7 - seed * 2.3) *
                             sin(d.z * 4.9 + seed * 3.7);
    float needleMask = smoothstep(0.45, 0.75,
        abs(sin(d.x * 17.0 + seed) * sin(d.y * 13.0 + seed * 1.7)));
    float fine = mix(0.75 + 0.25 * clump, 0.62 + 0.38 * needleMask, coniferWeight);
    vec3 base = mix(dominantColor, dominantColor * 0.72, (1.0 - canopyDensity) * 0.35);
    base = mix(base, seasonalColor, clamp(seasonTint, 0.0, 1.0) * 0.30);
    return clamp(base * fine, vec3(0.0), vec3(1.0));
}

float botanicalCanopyOpacity(float crownDensity, float levelDensityScale,
                             float lodFactor) {
    float d = clamp(crownDensity * levelDensityScale * lodFactor, 0.0, 1.0);
    return clamp(d * 1.15, 0.12, 0.96);
}

vec4 botanicalCanopyCrossFade(vec3 oldColor, vec3 newColor, float oldOpacity,
                              float newOpacity, float crossFade) {
    float t = clamp(crossFade, 0.0, 1.0);
    vec3 col = mix(oldColor, newColor, t);
    float opacity = max(oldOpacity * (1.0 - t) + newOpacity * t,
                        max(oldOpacity, newOpacity) * 0.72);
    return vec4(col, opacity);
}

vec3 botanicalForestPatchColor(vec3 dominant, vec3 seasonal, float canopyCoverage,
                               float heightVariation, vec2 patchUV, float seed) {
    float patchNoise = 0.5 + 0.5 * sin(patchUV.x * 4.0 + seed) *
                                    sin(patchUV.y * 3.0 - seed * 1.3);
    vec3 col = mix(dominant, seasonal, 0.22 + 0.18 * patchNoise);
    col *= 0.72 + 0.45 * clamp(canopyCoverage, 0.0, 1.0) *
                          (0.7 + 0.3 * heightVariation);
    return clamp(col, vec3(0.0), vec3(1.0));
}

#endif // BOTANICAL_CANOPY_GLSL
