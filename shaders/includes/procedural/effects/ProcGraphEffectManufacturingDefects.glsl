#ifndef PROC_GRAPH_EFFECT_MANUFACTURING_GLSL
#define PROC_GRAPH_EFFECT_MANUFACTURING_GLSL

// Realism effect operator MANUFACTURING: ManufacturingDefects. Included inside the shading operator
// branch scope; shares v/strength/freq/width/f3/fbm/grain/nodeSeed directly.
        // vo is evaluated once in procGraphEvaluateValueLod for all Voronoi effects.
        const float pit = 1.0 - smoothstep(0.0, max(width, 0.01),
                                           vo.edge);
        const float m = (pit * 0.55 + grain * 0.45) * strength;
        procGraphBlendMaterialFrom(v, nodeMatAlbedo, nodeMatResponse, matSlot, m * 0.65);
        v.roughness = clamp(v.roughness + 0.12 * m, 0.02, 1.0);
        v.height = clamp(v.height - 0.06 * m, 0.0, 1.0);
    

#endif // PROC_GRAPH_EFFECT_MANUFACTURING_GLSL
