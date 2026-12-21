#ifndef PROC_GRAPH_EFFECT_DIRECTIONAL_WEAR_GLSL
#define PROC_GRAPH_EFFECT_DIRECTIONAL_WEAR_GLSL

// Realism effect operator DIRECTIONAL_WEAR: DirectionalWear. Included inside the shading operator
// branch scope; shares v/strength/freq/width/f3/fbm/grain/nodeSeed directly.
        const float dirN = graphNoise[2];
        const float m = (0.5 + 0.5 * dirN) * strength;
        procGraphBlendMaterialFrom(v, nodeMatAlbedo, nodeMatResponse, matSlot, m * 0.55);
        v.albedo *= 0.90 + 0.18 * m;
        v.roughness = clamp(v.roughness - 0.10 * m, 0.02, 1.0);
    

#endif // PROC_GRAPH_EFFECT_DIRECTIONAL_WEAR_GLSL
