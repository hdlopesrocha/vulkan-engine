#pragma once

#include <array>
#include <cstdint>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/world/wildlife/anatomy/WildlifeAnatomyLimits.hpp"
#include "src/world/wildlife/pose/WildlifeTransform.hpp"

// Posed tail chain and tip transform (local metres). Bushy lobes and feather
// fans are derived from the posed chain in the builder so they stay attached.
struct WildlifeTailPose {
    bool valid = false;
    std::array<glm::vec3, kWildlifeMaxChainNodes> nodes{};
    std::array<glm::quat, kWildlifeMaxChainNodes> segmentRotations{};
    std::uint8_t nodeCount = 0u;
    bool hasTip = false;
    WildlifeTransform tipTransform{};
};
