#pragma once

#include <cstdint>
#include <glm/glm.hpp>

// GPU mirror of src/geometry/materials/MaterialVariation (16 bytes, std430-safe).
struct alignas(16) MaterialVariationGpu {
    uint32_t materialIndex = 0;
    float weight = 1.0f;
    float bias = 0.0f;
    uint32_t flags = 0;
};
static_assert(sizeof(MaterialVariationGpu) == 16, "MaterialVariationGpu must be 16 bytes");
