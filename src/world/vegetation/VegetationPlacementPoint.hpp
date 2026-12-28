#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/world/vegetation/VegetationLayer.hpp"

// One deterministic world-space placed candidate produced by
// VegetationSpatialSampler. `id` is the stable two's-complement cell key
// (cellX high bits, cellZ low bits) so negative and large coordinates remain
// unique and reproducible.
struct VegetationPlacementPoint {
    glm::vec2 position{0.0f};
    float density = 0.0f;
    int32_t cellX = 0;
    int32_t cellZ = 0;
    std::uint64_t id = 0;
    std::uint32_t profileIndex = 0;
    VegetationLayer layer = VegetationLayer::Grass;
};
