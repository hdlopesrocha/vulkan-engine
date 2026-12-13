#ifndef SDF_EFFECT_RIDGED_NOISE_DISTORT_GLSL
#define SDF_EFFECT_RIDGED_NOISE_DISTORT_GLSL

// CPU RidgedNoiseDistortDistanceEffect mirror: three decorrelated six-octave
// ridged fields used as a domain warp. Each field is remapped from its [0, 1]
// ridge range to [-1, 1] before the brush applies the amplitude.
vec3 sdfEffectRidgedDistort(vec3 p, float frequency, float brightness,
                            float contrast) {
    float rx = 2.0 * sdfEffectRidgedFractal(p, frequency, vec3(0.0)) - 1.0;
    float ry = 2.0 * sdfEffectRidgedFractal(p, frequency, vec3(100.0)) - 1.0;
    float rz = 2.0 * sdfEffectRidgedFractal(p, frequency, vec3(200.0)) - 1.0;
    return vec3(sdfEffectBc(rx, brightness, contrast),
                sdfEffectBc(ry, brightness, contrast),
                sdfEffectBc(rz, brightness, contrast));
}

#endif // SDF_EFFECT_RIDGED_NOISE_DISTORT_GLSL
