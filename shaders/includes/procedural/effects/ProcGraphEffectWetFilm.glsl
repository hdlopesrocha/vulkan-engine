#ifndef PROC_GRAPH_EFFECT_WET_FILM_GLSL
#define PROC_GRAPH_EFFECT_WET_FILM_GLSL

// Realism effect operator WET_FILM: WetFilm. Included inside the shading operator
// branch scope; shares v/strength/freq/width/f3/fbm/grain/nodeSeed directly.
        const float m = smoothstep(0.20, 0.78, fbm) * strength;
        procGraphBlendMaterialFrom(v, nodeMatAlbedo, nodeMatResponse, matSlot, m * 0.55);
        v.albedo *= 1.0 - 0.18 * m;
        v.roughness = mix(v.roughness, 0.09, clamp(m * 0.9, 0.0, 1.0));
        v.ao = mix(v.ao, 1.0, m * 0.35);
        v.wet = max(v.wet, clamp(m, 0.0, 1.0));
        v.water = max(v.water, clamp(m * 0.55, 0.0, 1.0));
    

#endif // PROC_GRAPH_EFFECT_WET_FILM_GLSL
