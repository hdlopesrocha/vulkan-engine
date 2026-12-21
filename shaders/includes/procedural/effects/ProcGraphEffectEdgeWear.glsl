#ifndef PROC_GRAPH_EFFECT_EDGE_WEAR_GLSL
#define PROC_GRAPH_EFFECT_EDGE_WEAR_GLSL

// Realism effect operator EDGE_WEAR: EdgeWear. Included inside the shading operator
// branch scope; shares v/strength/freq/width/f3/fbm/grain/nodeSeed directly.
        const float m = smoothstep(0.48, 0.82, grain) * strength;
        procGraphBlendMaterialFrom(v, nodeMatAlbedo, nodeMatResponse, matSlot, m * 0.75);
        v.albedo = mix(v.albedo, clamp(v.albedo * 1.28 + 0.04, 0.0, 1.0),
                       m * 0.55);
        v.roughness = clamp(v.roughness - 0.08 * m, 0.02, 1.0);
    

#endif // PROC_GRAPH_EFFECT_EDGE_WEAR_GLSL
