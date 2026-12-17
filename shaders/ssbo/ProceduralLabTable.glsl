#ifndef PROCEDURAL_LAB_TABLE_GLSL
#define PROCEDURAL_LAB_TABLE_GLSL

// Procedural Texture Lab composition table (set 0 binding 46). Fixed-size
// record updated in place by the host-coherent buffer; the lab brush routes
// here instead of the per-base profile table at binding 45.
#include "../types/ProceduralLabGpu.glsl"

layout(std430, set = 0, binding = 46) readonly buffer ProceduralLabTable {
    ProceduralLabGpuTable proceduralLab;
};

#endif // PROCEDURAL_LAB_TABLE_GLSL
