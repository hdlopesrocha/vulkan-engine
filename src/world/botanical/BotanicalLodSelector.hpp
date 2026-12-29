#pragma once

#include <glm/glm.hpp>

#include "src/world/botanical/BotanicalLodLevel.hpp"
#include "src/world/botanical/BotanicalLodPolicy.hpp"
#include "src/world/botanical/BotanicalLodSelection.hpp"

// Projects an object's screen-space size and distance to a stable LOD level
// with hysteresis and deterministic cross-fade/density conservation.
class BotanicalLodSelector {
public:
    static BotanicalLodSelection select(
        const glm::vec3& cameraPosition, const glm::vec3& viewDirection,
        float verticalFovDeg, float viewportHeightPixels,
        const glm::vec3& objectPosition, float objectHeight,
        float objectRadius, const BotanicalLodPolicy& policy,
        int previousLevel = -1);
};
