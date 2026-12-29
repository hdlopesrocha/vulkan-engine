#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/world/botanical/BotanicalBranchLevel.hpp"

// Compact branch hierarchy node. Stable id is derived from parent id and child
// ordinal so growth-stage filtering preserves identities across development.
struct BotanicalBranchNode {
    std::uint32_t id = 0u;
    std::uint32_t parentId = 0u; // 0 = trunk root (no parent)
    BotanicalBranchLevel level = BotanicalBranchLevel::Trunk;
    glm::vec3 start{0.0f};
    glm::vec3 end{0.0f};
    glm::vec3 bend{0.0f};        // curve control offset from midpoint
    float baseRadius = 0.02f;
    float tipRadius = 0.012f;
    float length = 0.0f;
    float attachment = 0.0f;     // fraction along parent
    float health = 1.0f;         // 0 dead/broken .. 1 healthy
    float foliageCapacity = 0.0f;
    bool dead = false;
    bool broken = false;
    bool foliageAttachment = false;
};
