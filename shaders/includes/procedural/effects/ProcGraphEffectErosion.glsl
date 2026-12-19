#ifndef PROC_GRAPH_EFFECT_EROSION_GLSL
#define PROC_GRAPH_EFFECT_EROSION_GLSL

// Structural displacement effect operator EROSION: Erosion.
#include "../graph/ProcGraphCommon.glsl"

float procGraphEffectErosion(float noise, float strength) {
    return (0.5 - 0.5 * noise) * strength * 0.05;
}

#endif // PROC_GRAPH_EFFECT_EROSION_GLSL
