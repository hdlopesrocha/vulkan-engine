#ifndef PROC_GRAPH_VALUE_GLSL
#define PROC_GRAPH_VALUE_GLSL

// Full shading value and geometry-only minimal value. Material blend helpers
// read the scene procedural Lab graph tables (SceneBindings included by callers).
#include "ProcGraphCommon.glsl"


#ifdef OCTREE_PROCEDURAL_GEOMETRY_ONLY
// Trace/march variants only need the structural signed distance.
struct ProcGraphValue {
    float sd;
    float mask;
};
#else
struct ProcGraphValue {
    float sd;
    float height;
    vec3 albedo;
    float roughness;
    float metallic;
    float ao;
    float water;
    float wet;
    vec4 weights;
};

struct ProcGraphSample {
    float sd;
    float validity;
    vec3 albedo;
    float roughness;
    float metallic;
    float ao;
    float water;
    float wet;
    float height;
    float primaryWeight;
    float secondaryWeight;
    float jointWeight;
    float accentWeight;
};

vec4 procGraphMaterialWeights(uint mat) {
    if (mat == 0u) return vec4(1.0, 0.0, 0.0, 0.0);
    if (mat == 1u) return vec4(0.0, 1.0, 0.0, 0.0);
    if (mat == 2u) return vec4(0.0, 0.0, 1.0, 0.0);
    if (mat == 3u || mat == 5u) return vec4(0.0, 0.0, 0.0, 1.0);
    return vec4(0.0, 0.0, 0.0, 0.0);
}

ProcGraphValue procGraphMaterialValueFrom(vec4 albedo, vec4 response,
                                          uint slot, float sd) {
    ProcGraphValue v;
    v.sd = sd;
    v.height = 0.5;
    v.albedo = albedo.rgb;
    v.roughness = clamp(albedo.w, 0.02, 1.0);
    v.metallic = clamp(response.x, 0.0, 1.0);
    v.ao = clamp(response.w, 0.0, 1.0);
    v.water = 0.0;
    v.wet = clamp(response.y, 0.0, 1.0) * 0.55;
    v.weights = procGraphMaterialWeights(min(slot, 5u));
    return v;
}

void procGraphBlendMaterialFrom(inout ProcGraphValue v, vec4 albedo,
                                vec4 response, uint slot, float t) {
    const float f = clamp(t, 0.0, 1.0);
    if (f <= 1.0e-5) return;
    v.albedo = mix(v.albedo, albedo.rgb, f);
    v.roughness = mix(v.roughness, clamp(albedo.w, 0.02, 1.0), f);
    v.metallic = mix(v.metallic, clamp(response.x, 0.0, 1.0), f);
    v.ao = mix(v.ao, clamp(response.w, 0.0, 1.0), f);
    v.weights = mix(v.weights, procGraphMaterialWeights(min(slot, 5u)), f);
}

ProcGraphValue procGraphBlendValue(ProcGraphValue a, ProcGraphValue b,
                                   float t) {
    const float f = clamp(t, 0.0, 1.0);
    ProcGraphValue r;
    r.sd = mix(a.sd, b.sd, f);
    r.height = mix(a.height, b.height, f);
    r.albedo = mix(a.albedo, b.albedo, f);
    r.roughness = mix(a.roughness, b.roughness, f);
    r.metallic = mix(a.metallic, b.metallic, f);
    r.ao = mix(a.ao, b.ao, f);
    r.water = mix(a.water, b.water, f);
    r.wet = mix(a.wet, b.wet, f);
    r.weights = mix(a.weights, b.weights, f);
    return r;
}
#endif

#endif // PROC_GRAPH_VALUE_GLSL
