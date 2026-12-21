#ifndef PROC_GRAPH_EFFECT_WEATHERING_GLSL
#define PROC_GRAPH_EFFECT_WEATHERING_GLSL

// Realism effect operator WEATHERING: Weathering. Included inside the shading operator
// branch scope; shares v/strength/freq/width/f3/fbm/grain/nodeSeed directly.
        const float m = strength * fbm;
        procGraphBlendMaterialFrom(v, nodeMatAlbedo, nodeMatResponse, matSlot, m * 0.55);
        v.albedo *= 1.0 - 0.16 * m;
        v.roughness = clamp(v.roughness + 0.12 * m, 0.02, 1.0);
        v.height = clamp(v.height + fbm * 0.08, 0.0, 1.0);
    

#endif // PROC_GRAPH_EFFECT_WEATHERING_GLSL
