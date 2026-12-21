#ifndef PROC_GRAPH_EFFECT_PUDDLES_GLSL
#define PROC_GRAPH_EFFECT_PUDDLES_GLSL

// Realism effect operator PUDDLES: Puddles. Included inside the shading operator
// branch scope; shares v/strength/freq/width/f3/fbm/grain/nodeSeed directly.
        const float basin = smoothstep(0.0, max(width, 0.05), v.sd);
        const float m = smoothstep(0.20, 0.62,
                                   fbm * 0.72 + basin * 0.48) * strength;
        procGraphBlendMaterialFrom(v, nodeMatAlbedo, nodeMatResponse, matSlot, m);
        v.albedo = mix(v.albedo, vec3(0.020, 0.032, 0.038), m * 0.55);
        v.roughness = mix(v.roughness, 0.035, clamp(m * 0.95, 0.0, 1.0));
        v.metallic *= 1.0 - 0.8 * m;
        v.ao = mix(v.ao, 1.0, m);
        v.water = max(v.water, clamp(m, 0.0, 1.0));
        v.wet = max(v.wet, clamp(m * 0.6, 0.0, 1.0));
    

#endif // PROC_GRAPH_EFFECT_PUDDLES_GLSL
