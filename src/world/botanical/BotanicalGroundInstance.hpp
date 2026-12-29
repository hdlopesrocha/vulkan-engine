#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/world/botanical/BotanicalGroundCategory.hpp"

// One deterministic ground-cover clump/plant instance. Stable id is derived
// from world cell + species + seed, so chunk streaming/reloads preserve
// identity and positions.
struct BotanicalGroundInstance {
    std::uint64_t id = 0u;
    std::uint32_t speciesIndex = 0u;
    BotanicalGroundCategory category = BotanicalGroundCategory::Grasses;
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    float scale = 1.0f;
    float rotationYaw = 0.0f;
    float phenologyScale = 1.0f;
    float dryness = 0.0f;
    float flowerVisibility = 0.0f;
    glm::vec3 tint{1.0f};
    int lod = 0;
};
