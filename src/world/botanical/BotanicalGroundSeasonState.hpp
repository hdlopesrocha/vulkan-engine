#pragma once

#include <glm/glm.hpp>

// Seasonal appearance state derived from a ground species profile.
struct BotanicalGroundSeasonState {
    float growthScale = 1.0f;   // 0 dormant .. 1 full
    float dryness = 0.0f;       // 0 green .. 1 dry/senescent
    float flowerVisibility = 0.0f;
    float litterFall = 0.0f;    // leaf/needle fall rate
    glm::vec3 tint{1.0f};
};
