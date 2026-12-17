#pragma once

#include <cstddef>
#include <cstdint>

#include <glm/glm.hpp>

// std430 GPU mirror of the reusable SDF graph program. Mirrors
// shaders/types/ProceduralSdfGraphGpu.glsl. One graph record is embedded per
// studio definition and per lab composition entry in ProceduralLabGpuTable
// (set 0 binding 46).
inline constexpr uint32_t kProceduralSdfGraphGpuMaxNodes = 24u;
inline constexpr uint32_t kProceduralSdfGraphGpuMaxMaterials = 6u;

struct ProceduralSdfGraphNodeGpu {
    // x op id, y flags (bit0 enabled), z inputA, w inputB
    glm::uvec4 code{0u};
    glm::vec4 paramsA{0.0f};
    glm::vec4 paramsB{0.0f};
    // x material slot, y scale level (0 macro, 1 medium, 2 micro), z seed, w reserved
    glm::uvec4 meta{0u};
};

struct ProceduralSdfGraphMaterialGpu {
    // rgb albedo, w roughness
    glm::vec4 albedo{0.5f, 0.5f, 0.5f, 0.75f};
    // x metallic, y wetness, z relief scale, w AO strength
    glm::vec4 response{0.0f, 0.0f, 1.0f, 0.75f};
};

struct ProceduralSdfGraphGpu {
    // x node count, y base material id, z graph version, w output node index
    glm::uvec4 header{0u};
    // x macro scale, y medium scale, z micro scale, w flags
    glm::vec4 params{1.0f, 4.0f, 16.0f, 0.0f};
    ProceduralSdfGraphMaterialGpu materials[kProceduralSdfGraphGpuMaxMaterials];
    ProceduralSdfGraphNodeGpu nodes[kProceduralSdfGraphGpuMaxNodes];
};

static_assert(sizeof(ProceduralSdfGraphNodeGpu) == 64,
              "ProceduralSdfGraphNodeGpu must be 64 bytes");
static_assert(sizeof(ProceduralSdfGraphMaterialGpu) == 32,
              "ProceduralSdfGraphMaterialGpu must be 32 bytes");
static_assert(sizeof(ProceduralSdfGraphGpu) == 1760,
              "ProceduralSdfGraphGpu must be 1760 bytes");
static_assert(offsetof(ProceduralSdfGraphGpu, materials) == 32,
              "graph materials offset");
static_assert(offsetof(ProceduralSdfGraphGpu, nodes) == 224,
              "graph nodes offset");
