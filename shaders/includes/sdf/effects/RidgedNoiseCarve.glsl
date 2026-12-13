#ifndef SDF_EFFECT_RIDGED_NOISE_CARVE_GLSL
#define SDF_EFFECT_RIDGED_NOISE_CARVE_GLSL

// CPU RidgedNoiseCarveDistanceEffect mirror: positive-only thresholded ridge
// field added to the distance. threshold is applied to the raw normalized
// value, before the caller's brightness/contrast transfer.
float sdfEffectRidgedCarveFractal(vec3 p, float threshold, float frequency) {
    float ridge = sdfEffectRidgedFractal(p, frequency, vec3(0.0));
    if (ridge > threshold) return ridge - threshold;
    return 0.0;
}

#endif // SDF_EFFECT_RIDGED_NOISE_CARVE_GLSL
