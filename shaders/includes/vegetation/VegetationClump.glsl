#ifndef VEGETATION_CLUMP_GLSL
#define VEGETATION_CLUMP_GLSL

// Deterministic world-space vegetation clumping field. Mirrors
// src/world/vegetation/VegetationClump.hpp (the CPU placement sampler uses the same formula)
// for the VegetationClump debug view. Range [0.55, 1.0]: 1 = dense clump,
// 0.55 = clearing/gap; it depends only on world position so it is coherent
// across octree chunks and LOD boundaries.
float vegetationClump(vec3 p) {
    float n =
        0.42 * sin(p.x * 0.071 + 1.7) * sin(p.z * 0.083 + 0.4) +
        0.28 * sin(p.x * 0.173 - p.z * 0.117 + p.y * 0.041 + 2.1) +
        0.18 * sin(p.z * 0.310 + p.x * 0.230 + 0.8) +
        0.12 * sin((p.x + p.z) * 0.510 + p.y * 0.093 + 4.3);
    return 0.55 + 0.45 * smoothstep(-0.35, 0.55, n);
}

#endif // VEGETATION_CLUMP_GLSL
