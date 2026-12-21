#ifndef SURFACE_EFFECT_MASK_GLSL
#define SURFACE_EFFECT_MASK_GLSL

// Appearance-mode pattern facade: the unified pattern generator lives in
// SurfaceEffectMaskCore.glsl so geometric field tracing and shading execute
// the exact same compact operators.
#include "SurfaceEffectMaskCore.glsl"

float seLayerPatternCoverage(int li, vec3 q, vec3 worldPos, vec3 geomNormal,
                             float pixelQ, out float featureScale) {
    return sePatternCoverage(li, q, geomNormal, pixelQ, featureScale);
}

#endif // SURFACE_EFFECT_MASK_GLSL
