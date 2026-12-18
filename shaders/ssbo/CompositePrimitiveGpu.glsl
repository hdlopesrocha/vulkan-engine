#ifndef COMPOSITE_PRIMITIVE_GPU_GLSL
#define COMPOSITE_PRIMITIVE_GPU_GLSL

// 10 x vec4 = 160 bytes, std430. Mirrors src/geometry/sdf/gpu_types/CompositePrimitiveGpu.hpp
// and feeds the existing brushPrimitiveAt() convention in BrushSdf.glsl.
struct CompositePrimitiveGpu {
    vec4 translate;    // xyz = world translate
    vec4 scale;        // xyz = primitive scale
    vec4 rotation;     // quaternion xyzw
    vec4 params0;      // capsule a/r, torus radii, tapered radii, or prism sides/radius/halfDepth
    vec4 params1;      // capsule b/w
    vec4 effect0;      // amplitude, frequency, threshold, cellSize
    vec4 effect1;      // brightness, contrast, unused, unused
    vec4 sweepStart;   // xyz = previous world translate
    uvec4 flags;       // x sdfType, y effect+1, z material, w sweep
    vec4 bevel;        // x = sampling-scale edge bevel
};

#endif // COMPOSITE_PRIMITIVE_GPU_GLSL
