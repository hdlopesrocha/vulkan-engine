#ifndef PROC_GRAPH_EFFECT_INCLUSIONS_GLSL
#define PROC_GRAPH_EFFECT_INCLUSIONS_GLSL

// Realism effect operator INCLUSIONS: Inclusions. Included inside the shading operator
// branch scope; shares v/strength/freq/width/f3/fbm/grain/nodeSeed directly.
        const ProcVoronoi3 vo = procTileVoronoi3(
            q * f3, f3, min(0.85, node.paramsB.x + 0.25), nodeSeed);
        const float m = smoothstep(0.72, 0.92, vo.hash) * strength;
        procGraphBlendMaterial(v, useEntryGraphs, graphIndex, mat, m * 0.9);
        v.roughness = mix(v.roughness, 0.52, m * 0.5);
        v.height = clamp(v.height + m * 0.06, 0.0, 1.0);
    

#endif // PROC_GRAPH_EFFECT_INCLUSIONS_GLSL
