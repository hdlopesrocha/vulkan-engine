#ifndef PROC_GRAPH_EFFECT_LAVA_GLSL
#define PROC_GRAPH_EFFECT_LAVA_GLSL

// Realism effect operator LAVA: Lava. Included inside the shading operator
// branch scope; shares v/strength/freq/width/f3/fbm/grain/nodeSeed directly.
        const ProcVoronoi3 vo = procTileVoronoi3(
            q * f3, f3, 0.55, nodeSeed);
        const float line = 1.0 - smoothstep(0.0, max(width, 0.03),
                                            vo.edge);
        const float m = line * strength;
        procGraphBlendMaterial(v, useEntryGraphs, graphIndex, mat, m);
        v.albedo = mix(v.albedo, vec3(1.0, 0.28, 0.025), m * 0.85);
        v.roughness = mix(v.roughness, 0.28, m * 0.7);
        v.metallic = mix(v.metallic, 0.0, m);
        v.height = clamp(v.height - 0.05 * m, 0.0, 1.0);
    

#endif // PROC_GRAPH_EFFECT_LAVA_GLSL
