#ifndef PROC_GRAPH_EFFECT_DISPLACE_GLSL
#define PROC_GRAPH_EFFECT_DISPLACE_GLSL

// Structural displacement effect operator DISPLACE: Displace.
#include "../graph/ProcGraphCommon.glsl"

float procGraphEffectDisplace(float noise, float strength) {
    return noise * strength * 0.05;
}

#endif // PROC_GRAPH_EFFECT_DISPLACE_GLSL
