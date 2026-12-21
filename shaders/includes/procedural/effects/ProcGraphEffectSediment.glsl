#ifndef PROC_GRAPH_EFFECT_SEDIMENT_GLSL
#define PROC_GRAPH_EFFECT_SEDIMENT_GLSL

// Realism effect operator SEDIMENT: Sediment. Included inside the shading operator
// branch scope; shares v/strength/freq/width/f3/fbm/grain/nodeSeed directly.
        const float low = clamp(0.5 + 0.5 * v.sd * 2.5, 0.0, 1.0);
        const float m = smoothstep(0.45, 0.84, fbm * 0.7 + low * 0.4) *
                        strength;
        procGraphBlendMaterialFrom(v, nodeMatAlbedo, nodeMatResponse, matSlot, m * 0.75);
        v.roughness = clamp(v.roughness + 0.10 * m, 0.02, 1.0);
    

#endif // PROC_GRAPH_EFFECT_SEDIMENT_GLSL
