#pragma once

#include <glm/glm.hpp>

// Result of evaluating leaf translucency/backlighting for one light/view pair.
struct BotanicalLeafOpticsSample {
    glm::vec3 frontRadiance{0.0f};
    glm::vec3 transmittedRadiance{0.0f};
    float transmittance = 0.0f;
    float thicknessAttenuation = 1.0f;
    float backlight = 0.0f;
    float specular = 0.0f;
    float seasonalDrop = 0.0f;
    float wetFactor = 0.0f;
};
