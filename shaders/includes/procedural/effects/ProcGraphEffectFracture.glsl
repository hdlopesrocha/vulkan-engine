#ifndef PROC_GRAPH_EFFECT_FRACTURE_GLSL
#define PROC_GRAPH_EFFECT_FRACTURE_GLSL

// Structural displacement effect operator FRACTURE: Fracture.
#include "../graph/ProcGraphCommon.glsl"

float procGraphEffectFracture(vec3 q, float freq, float width, float nodeSeed, float strength) {
    const vec3 f3 = vec3(max(1.0, floor(freq + 0.5)),
                         max(1.0, floor(freq * 1.6 + 0.5)),
                         max(1.0, floor(freq * 0.7 + 0.5)));
    const ProcVoronoi3 vo = procTileVoronoi3(q * f3, f3, 0.55, nodeSeed);
    const float crack = 1.0 - smoothstep(0.0, max(width, 0.02), vo.edge);
    return crack * strength * 0.075;
}

#endif // PROC_GRAPH_EFFECT_FRACTURE_GLSL
