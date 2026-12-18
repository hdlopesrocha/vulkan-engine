#ifndef PROCEDURAL_SDF_GRAPH_GPU_GLSL
#define PROCEDURAL_SDF_GRAPH_GPU_GLSL

// Pure std430 GPU graph records. Mirrors src/render/gpu/ssbo/ProceduralSdfGraphGpu.hpp.
struct ProceduralSdfGraphNodeGpu {
    uvec4 code;     // x op, y flags (bit0 enabled), z inputA, w inputB
    vec4 paramsA;   // op-specific primary parameters
    vec4 paramsB;   // op-specific secondary parameters
    uvec4 meta;     // x material slot, y scale level, z seed, w reserved
};

struct ProceduralSdfGraphMaterialGpu {
    vec4 albedo;    // rgb albedo, w roughness
    vec4 response;  // x metallic, y wetness, z relief scale, w AO strength
};

struct ProceduralSdfGraphGpu {
    uvec4 header;   // x node count, y base id, z version, w output node
    vec4 params;    // x macro scale, y medium scale, z micro scale, w flags
    ProceduralSdfGraphMaterialGpu materials[6];
    ProceduralSdfGraphNodeGpu nodes[24];
};

#endif // PROCEDURAL_SDF_GRAPH_GPU_GLSL
