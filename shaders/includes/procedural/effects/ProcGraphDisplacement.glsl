#ifndef PROC_GRAPH_DISPLACEMENT_GLSL
#define PROC_GRAPH_DISPLACEMENT_GLSL

// Structural displacement operator library; each effect owns its own file.
#include "ProcGraphEffectDisplace.glsl"
#include "ProcGraphEffectStrata.glsl"
#include "ProcGraphEffectTerrace.glsl"
#include "ProcGraphEffectFracture.glsl"
#include "ProcGraphEffectErosion.glsl"

float procGraphDisplacementDeltaNonFracture(
        uint op, vec3 q, float noise, float strength, float freq,
        float width, float nodeSeed) {
    if (op == PROC_GRAPH_OP_DISPLACE)
        return procGraphEffectDisplace(noise, strength);
    if (op == PROC_GRAPH_OP_STRATA)
        return procGraphEffectStrata(q, freq, nodeSeed, strength);
    if (op == PROC_GRAPH_OP_TERRACE)
        return procGraphEffectTerrace(noise, strength);
    return procGraphEffectErosion(noise, strength);
}

float procGraphDisplacementDelta(uint op, vec3 q, float noise, float strength,
                                 float freq, float width, float nodeSeed) {
    if (op == PROC_GRAPH_OP_DISPLACE)
        return procGraphEffectDisplace(noise, strength);
    if (op == PROC_GRAPH_OP_STRATA)
        return procGraphEffectStrata(q, freq, nodeSeed, strength);
    if (op == PROC_GRAPH_OP_TERRACE)
        return procGraphEffectTerrace(noise, strength);
    if (op == PROC_GRAPH_OP_FRACTURE)
        return procGraphEffectFracture(q, freq, width, nodeSeed, strength);
    return procGraphEffectErosion(noise, strength);
}

#endif // PROC_GRAPH_DISPLACEMENT_GLSL
