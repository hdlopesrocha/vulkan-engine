#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/world/botanical/BotanicalBranchLevel.hpp"

// Deformation result for one branch hierarchy node. `offset` is the
// accumulated world-space displacement including parent motion; `localOffset`
// is the additional bend of this branch relative to its parent.
struct BotanicalWindNodeDeformation {
    std::uint32_t id = 0u;
    std::uint32_t parentId = 0u;
    BotanicalBranchLevel level = BotanicalBranchLevel::Trunk;
    glm::vec3 offset{0.0f};
    glm::vec3 localOffset{0.0f};
    float bendAngle = 0.0f;
    float leafOffset = 0.0f;
    float flutterPhase = 0.0f;
    float flutterAmplitude = 0.0f;
    bool detailActive = true;
};
