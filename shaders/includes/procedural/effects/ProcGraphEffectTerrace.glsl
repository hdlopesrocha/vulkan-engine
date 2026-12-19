#ifndef PROC_GRAPH_EFFECT_TERRACE_GLSL
#define PROC_GRAPH_EFFECT_TERRACE_GLSL

// Structural displacement effect operator TERRACE: Terrace.
#include "../graph/ProcGraphCommon.glsl"

float procGraphEffectTerrace(float noise, float strength) {
    const float n = 0.5 + 0.5 * noise;
    const float terr = floor(n * 4.0) / 4.0 + 0.125;
    return (terr - n) * strength * 0.10;
}

#endif // PROC_GRAPH_EFFECT_TERRACE_GLSL
