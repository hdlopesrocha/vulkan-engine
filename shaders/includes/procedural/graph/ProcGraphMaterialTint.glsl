#ifndef PROC_GRAPH_MATERIAL_TINT_GLSL
#define PROC_GRAPH_MATERIAL_TINT_GLSL

#include "ProcGraphValue.glsl"

void procGraphApplyMaterialTint(inout ProcGraphValue v, vec4 albedo,
                                vec4 response, uint slot, float strength,
                                float freq, float noise) {
    const float tn = 0.5 + 0.5 * noise;
    const float m = clamp(strength, 0.0, 1.0) * (0.65 + 0.35 * tn);
    procGraphBlendMaterialFrom(v, albedo, response, slot, m);
}

#endif // PROC_GRAPH_MATERIAL_TINT_GLSL
