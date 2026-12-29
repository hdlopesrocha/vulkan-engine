#pragma once

#include <glm/glm.hpp>

// Approximate canopy light distribution result: interception, understory and
// ground illumination, shadow factor, gap variation and ambient tint.
struct BotanicalCanopyLightResult {
    float interception = 0.5f;
    float understoryLight = 0.5f;
    float groundLight = 0.5f;
    float shadowFactor = 0.5f;
    float gapVariation = 0.0f;
    float directFraction = 0.6f;
    float diffuseFraction = 0.4f;
    glm::vec3 ambientTint{0.55f, 0.60f, 0.65f};
    glm::vec3 transmittedTint{0.30f, 0.42f, 0.16f};
};
