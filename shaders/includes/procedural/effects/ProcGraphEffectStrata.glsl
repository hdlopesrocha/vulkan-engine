#ifndef PROC_GRAPH_EFFECT_STRATA_GLSL
#define PROC_GRAPH_EFFECT_STRATA_GLSL

// Structural displacement effect operator STRATA: Strata.
#include "../graph/ProcGraphCommon.glsl"

float procGraphEffectStrata(vec3 q, float freq, float nodeSeed, float strength) {
    const float band = proc3WaveStatic(
        q, vec3(1.0, max(1.0, floor(freq + 0.5)), 1.0), nodeSeed);
    return band * strength * 0.065;
}

#endif // PROC_GRAPH_EFFECT_STRATA_GLSL
