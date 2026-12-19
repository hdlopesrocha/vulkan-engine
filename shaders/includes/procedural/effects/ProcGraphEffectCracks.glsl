#ifndef PROC_GRAPH_EFFECT_CRACKS_GLSL
#define PROC_GRAPH_EFFECT_CRACKS_GLSL

// Realism effect operator CRACKS: Cracks. Included inside the shading operator
// branch scope; shares v/strength/freq/width/f3/fbm/grain/nodeSeed directly.
        const ProcVoronoi3 vo = procTileVoronoi3(
            q * f3, f3, 0.55, nodeSeed);
        const float line = 1.0 - smoothstep(0.0, max(width, 0.02),
                                            vo.edge);
        const float m = line * strength;
        procGraphBlendMaterial(v, useEntryGraphs, graphIndex, mat, m);
        v.albedo *= 1.0 - 0.34 * m;
        v.roughness = clamp(v.roughness + 0.10 * m, 0.02, 1.0);
        v.height = clamp(v.height - 0.10 * m, 0.0, 1.0);
    

#endif // PROC_GRAPH_EFFECT_CRACKS_GLSL
