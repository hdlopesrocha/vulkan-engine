#ifndef PROC_GRAPH_EFFECT_MINERAL_GLSL
#define PROC_GRAPH_EFFECT_MINERAL_GLSL

// Realism effect operator MINERAL: Mineral. Included inside the shading operator
// branch scope; shares v/strength/freq/width/f3/fbm/grain/nodeSeed directly.
        // vo is evaluated once in procGraphEvaluateValueLod for all Voronoi effects.
        const float spark = smoothstep(0.68, 0.92, vo.hash) * strength;
        procGraphBlendMaterialFrom(v, nodeMatAlbedo, nodeMatResponse, matSlot, spark * 0.78);
        v.roughness = mix(v.roughness, 0.16, spark * 0.5);
        v.metallic = mix(v.metallic, 0.25, spark * 0.3);
        v.height = clamp(v.height + spark * 0.03, 0.0, 1.0);
    

#endif // PROC_GRAPH_EFFECT_MINERAL_GLSL
