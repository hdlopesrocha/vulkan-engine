#pragma once

#include <cstddef>

#include <glm/glm.hpp>

#include "src/geometry/procedural/gpu_types/ProceduralTextureParamsGpu.hpp"

// GPU mirror of one active composition entry in the Procedural Texture Lab
// (std430, 336 bytes). Mirrors ProceduralLabEntryGpu in
// shaders/types/ProceduralLabGpu.glsl. `params` is the complete packed 288 B
// procedural profile for this independent material instance.
struct ProceduralLabEntryGpu {
    ProceduralTextureParamsGpu params;
    // x normalized relative coverage weight (sum over active entries == 1),
    // y per-entry mapping scale multiplier, z blend intensity [0..1],
    // w transition softness [0..1].
    glm::vec4 coverage;
    // x unique instance id, y catalogue base material index,
    // z random variation [0..1], w enabled (1 for packed active entries).
    glm::vec4 identity;
    // x region start [0..1], y region end [0..1], z region intensity [0..1],
    // w region edge softness [0..1].
    glm::vec4 region;
};

static_assert(sizeof(ProceduralLabEntryGpu) == 336,
              "ProceduralLabEntryGpu must be 336 bytes");
static_assert(offsetof(ProceduralLabEntryGpu, params) == 0,
              "ProceduralLabEntryGpu::params offset");
static_assert(offsetof(ProceduralLabEntryGpu, coverage) == 288,
              "ProceduralLabEntryGpu::coverage offset");
static_assert(offsetof(ProceduralLabEntryGpu, identity) == 304,
              "ProceduralLabEntryGpu::identity offset");
static_assert(offsetof(ProceduralLabEntryGpu, region) == 320,
              "ProceduralLabEntryGpu::region offset");
