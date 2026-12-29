#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/world/botanical/BotanicalLodLevel.hpp"

// Compact far-field individual tree representation preserving species
// identity, silhouette, crown density, colour and seasonal response without
// photographic billboards.
struct BotanicalCanopyDescriptor {
    std::string speciesId;
    BotanicalLodLevel lod = BotanicalLodLevel::Far;
    glm::vec3 center{0.0f};
    float height = 10.0f;
    float crownRadius = 3.0f;
    float crownHeight = 4.0f;
    float crownDensity = 0.6f;
    float crownIrregularity = 0.2f;
    float coniferWeight = 0.0f;
    float scaleLeafWeight = 0.0f;
    float opacity = 0.85f;
    float densityConservation = 1.0f;
    float crossFade = 0.0f;
    glm::vec3 crownColor{0.18f, 0.36f, 0.10f};
    glm::vec3 seasonalColor{0.32f, 0.42f, 0.14f};
    std::uint64_t seed = 0u;
};
