#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/world/botanical/BotanicalRootOrder.hpp"

// Compact structural root segment. Fine absorptive roots are aggregated in
// BotanicalFineRootCluster rather than individual SDF primitives.
struct BotanicalRootNode {
    std::uint32_t id = 0u;
    std::uint32_t parentId = 0u;
    BotanicalRootOrder order = BotanicalRootOrder::Collar;
    glm::vec3 start{0.0f};
    glm::vec3 end{0.0f};
    glm::vec3 bend{0.0f};
    float baseRadius = 0.03f;
    float tipRadius = 0.015f;
    float length = 0.0f;
    float depth = 0.0f;
    float health = 1.0f;
    bool surface = false;
    bool dead = false;
    bool broken = false;

    bool operator==(const BotanicalRootNode&) const = default;
};
