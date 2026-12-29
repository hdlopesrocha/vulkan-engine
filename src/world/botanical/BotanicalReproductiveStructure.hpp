#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/world/botanical/BotanicalReproductiveStage.hpp"

// Persistent identity of one reproductive site. The structure transitions
// through flower/fruit/seed appearance without changing id, position or
// attachment; scales describe the current stage geometry.
struct BotanicalReproductiveStructure {
    std::uint32_t id = 0u;
    std::uint32_t attachmentNodeId = 0u;
    glm::vec3 position{0.0f};
    glm::vec3 axis{0.0f, 1.0f, 0.0f};
    float baseScale = 1.0f;
    float development = 0.0f;
    float flowerScale = 0.0f;
    float fruitScale = 0.0f;
    float seedScale = 0.0f;
    float maturity = 0.0f;
    BotanicalReproductiveStage stage =
        BotanicalReproductiveStage::BudFormation;
    bool flowerVisible = false;
    bool fruitVisible = false;
    bool seedVisible = false;
};
