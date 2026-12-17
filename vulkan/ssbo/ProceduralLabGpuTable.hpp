#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include <glm/glm.hpp>

#include "ProceduralLabEntryGpu.hpp"
#include "ProceduralSdfGraphGpu.hpp"

// Fixed-size scene table for the Procedural SDF Texture Studio composition
// (std430, 215632 bytes), mirrored by ProceduralLabGpuTable in
// shaders/types/ProceduralLabGpu.glsl and bound at set 0 binding 46.
// `definitionGraphs[113]` holds the authored individual GPU graph for every
// catalogue texture; `entryGraphs[8]` holds the live (possibly edited) graph
// for each active composition entry in bind order.
struct ProceduralLabGpuTable {
    // x active entry count (0..8), y distribution style, z noise algorithm,
    // w distribution seed.
    glm::uvec4 header;
    // rgb unassigned/background colour, w background coverage [0..1].
    glm::vec4 background;
    // x background roughness, y background metallic, z material coverage
    // (1 - background coverage), w global mapping scale.
    glm::vec4 backgroundResponse;
    // x noise scale (1/m), y frequency, z octaves (1..6), w persistence.
    glm::vec4 noiseA;
    // x domain warp, y cell jitter, z contrast, w transition softness.
    glm::vec4 noiseB;
    // x mapping space (0 world, 1 object), y inverse object scale,
    // z max radial/relief*Lq bound, w max live SDF relief (metres).
    glm::vec4 mapping;
    // Inverse object rotation quaternion (xyzw), used by object-space mapping.
    glm::vec4 objectInvRotation;
    std::array<ProceduralLabEntryGpu, 8> entries;
    std::array<ProceduralSdfGraphGpu, 113> definitionGraphs;
    std::array<ProceduralSdfGraphGpu, 8> entryGraphs;
};

static_assert(sizeof(ProceduralLabGpuTable) == 215632,
              "ProceduralLabGpuTable must be 215632 bytes");
static_assert(offsetof(ProceduralLabGpuTable, header) == 0, "header offset");
static_assert(offsetof(ProceduralLabGpuTable, background) == 16, "background offset");
static_assert(offsetof(ProceduralLabGpuTable, backgroundResponse) == 32,
              "backgroundResponse offset");
static_assert(offsetof(ProceduralLabGpuTable, noiseA) == 48, "noiseA offset");
static_assert(offsetof(ProceduralLabGpuTable, noiseB) == 64, "noiseB offset");
static_assert(offsetof(ProceduralLabGpuTable, mapping) == 80, "mapping offset");
static_assert(offsetof(ProceduralLabGpuTable, objectInvRotation) == 96,
              "objectInvRotation offset");
static_assert(offsetof(ProceduralLabGpuTable, entries) == 112, "entries offset");
static_assert(offsetof(ProceduralLabGpuTable, definitionGraphs) == 2672,
              "definitionGraphs offset");
static_assert(offsetof(ProceduralLabGpuTable, entryGraphs) == 201552,
              "entryGraphs offset");
