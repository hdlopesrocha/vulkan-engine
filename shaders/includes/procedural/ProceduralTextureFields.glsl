#ifndef PROCEDURAL_TEXTURE_FIELDS_GLSL
#define PROCEDURAL_TEXTURE_FIELDS_GLSL

// Generator-side adapter over the shared true-3D SDF procedural evaluator.
//
// The single source of truth for every family and subtype is
// ProceduralMaterial3D.glsl: real 3D SDF primitives, smooth/boolean CSG and
// periodic 3D noise composed from the four component percentages. The compute
// generator still writes the engine's five 2D texture arrays (albedo, normal,
// height, roughness, AO), so this adapter evaluates that 3D material at the
// canonical slice q = (u, v, 0.5) and returns the same ProcTexSample record the
// normal/preview stages consume. During ray marching and shading the scene
// shaders call the same 3D evaluator at the real world-space sample q, so the
// baked arrays are preview/fallback rather than the definition of the pattern.

#include "../../types/ProceduralTextureParamsGpu.glsl"
#include "../noise/ProceduralNoise.glsl"
#include "ProceduralSdf.glsl"
#include "ProceduralMaterial3D.glsl"

struct ProcTexSample {
    float height;      // raw height in [0,1], neutral 0.5
    vec3 albedo;       // linear RGB
    float roughness;   // [0.02,1]
    float ao;          // SDF cavity occlusion in [0,1], 1 = open
};

ProcTexSample procEvaluateTexture(const ProceduralTextureParamsGpu p, vec2 uv) {
    // The canonical 2D bake is a representative depth slice through the same
    // fully volumetric 3D SDF material used by the raymarcher. No family
    // evaluator samples a fixed-depth 2D substitute here: procEvaluateMaterial3D
    // always evaluates the real 3D composition at `q`.
    const vec3 q = vec3(uv, 0.5);
    const Proc3Sample s = procEvaluateMaterial3D(p, q);
    ProcTexSample o;
    o.height = clamp(s.height, 0.0, 1.0);
    o.albedo = clamp(s.albedo, 0.0, 1.0);
    o.roughness = clamp(s.roughness, 0.02, 1.0);
    o.ao = clamp(s.ao, 0.0, 1.0);
    return o;
}

#endif // PROCEDURAL_TEXTURE_FIELDS_GLSL
