#ifndef PROC_GRAPH_EFFECT_CAVITY_DIRT_GLSL
#define PROC_GRAPH_EFFECT_CAVITY_DIRT_GLSL

// Realism effect operator CAVITY_DIRT: CavityDirt. Included inside the shading operator
// branch scope; shares v/strength/freq/width/f3/fbm/grain/nodeSeed directly.
        const float cavity = clamp(0.55 - v.sd * 1.6, 0.0, 1.0);
        const float m = smoothstep(0.30, 0.82, fbm * 0.65 +
                                               cavity * 0.55) * strength;
        procGraphBlendMaterialFrom(v, nodeMatAlbedo, nodeMatResponse, matSlot, m * 0.8);
        v.albedo *= 1.0 - 0.20 * m;
        v.roughness = clamp(v.roughness + 0.08 * m, 0.02, 1.0);
    

#endif // PROC_GRAPH_EFFECT_CAVITY_DIRT_GLSL
