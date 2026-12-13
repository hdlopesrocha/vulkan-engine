#ifndef SDF_EFFECT_RIDGED_NOISE_COMMON_GLSL
#define SDF_EFFECT_RIDGED_NOISE_COMMON_GLSL

// Normalized ridged multifractal in [0, 1]. |Perlin| folds the signed field
// into a crease at n = 0 and squaring sharpens the crest, so the result reads
// as sharp ridges rather than a smooth FBM. Six octaves at lacunarity 2 and
// gain 0.5 match RidgedNoiseDistortDistanceEffect /
// RidgedNoiseCarveDistanceEffect; seedOffset decorrelates per-axis fields in
// noise space (after the frequency scale).
float sdfEffectRidgedFractal(vec3 p, float frequency, vec3 seedOffset) {
    float total = 0.0;
    float norm = 0.0;
    float freq = frequency;
    float amp = 1.0;
    for (int i = 0; i < 6; ++i) {
        float n = perlinNoise3D(p * freq + seedOffset);
        float ridge = 1.0 - abs(n);
        ridge *= ridge;
        total += amp * ridge;
        norm += amp;
        freq *= 2.0;
        amp *= 0.5;
    }
    return total / max(norm, 1e-6);
}

#endif // SDF_EFFECT_RIDGED_NOISE_COMMON_GLSL
