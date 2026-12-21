#ifndef PROC_GRAPH_EFFECT_CORROSION_GLSL
#define PROC_GRAPH_EFFECT_CORROSION_GLSL

// Realism effect operator CORROSION: Corrosion. Included inside the shading operator
// branch scope; shares v/strength/freq/width/f3/fbm/grain/nodeSeed directly.
        const float mask = smoothstep(0.30, 0.75, fbm) * strength;
        procGraphBlendMaterialFrom(v, nodeMatAlbedo, nodeMatResponse, matSlot, mask * 0.92);
        v.albedo = mix(v.albedo, v.albedo * vec3(1.10, 0.72, 0.42),
                       mask * 0.45);
        v.roughness = clamp(v.roughness + 0.20 * mask, 0.02, 1.0);
        v.metallic *= 1.0 - 0.65 * mask;
        v.height = clamp(v.height - grain * 0.08 * mask, 0.0, 1.0);
    

#endif // PROC_GRAPH_EFFECT_CORROSION_GLSL
