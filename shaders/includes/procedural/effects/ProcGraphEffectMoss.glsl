#ifndef PROC_GRAPH_EFFECT_MOSS_GLSL
#define PROC_GRAPH_EFFECT_MOSS_GLSL

// Realism effect operator MOSS: Moss. Included inside the shading operator
// branch scope; shares v/strength/freq/width/f3/fbm/grain/nodeSeed directly.
        const float recess = clamp(1.0 - max(v.sd, 0.0) * 5.0, 0.0, 1.0);
        const float m = smoothstep(0.38, 0.78, fbm + recess * 0.18 +
                                               node.paramsB.z * 0.12) * strength;
        procGraphBlendMaterialFrom(v, nodeMatAlbedo, nodeMatResponse, matSlot, m * 0.85);
        v.roughness = clamp(v.roughness + 0.16 * m, 0.02, 1.0);
    

#endif // PROC_GRAPH_EFFECT_MOSS_GLSL
