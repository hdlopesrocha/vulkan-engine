#ifndef PROC_GRAPH_EFFECT_INCLUSIONS_GLSL
#define PROC_GRAPH_EFFECT_INCLUSIONS_GLSL

// Realism effect operator INCLUSIONS: Inclusions. Included inside the shading operator
// branch scope; shares v/strength/freq/width/f3/fbm/grain/nodeSeed directly.
        // vo is evaluated once in procGraphEvaluateValueLod for all Voronoi effects.
        const float m = smoothstep(0.72, 0.92, vo.hash) * strength;
        procGraphBlendMaterialFrom(v, nodeMatAlbedo, nodeMatResponse, matSlot, m * 0.9);
        v.roughness = mix(v.roughness, 0.52, m * 0.5);
        v.height = clamp(v.height + m * 0.06, 0.0, 1.0);
    

#endif // PROC_GRAPH_EFFECT_INCLUSIONS_GLSL
