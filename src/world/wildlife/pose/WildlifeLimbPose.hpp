#pragma once

#include <array>
#include <cstdint>

#include <glm/glm.hpp>

#include "src/world/wildlife/anatomy/WildlifeAnatomyLimits.hpp"

// Posed limb node chain in animal-local metres. Segment lengths are preserved
// from the rest chain by the analytic/hermite-bounded joint solver.
struct WildlifeLimbPose {
    std::array<glm::vec3, kWildlifeMaxLimbNodes> nodes{};
    std::uint8_t nodeCount = 0u;
    bool valid = false;
    bool contactSolved = false;
    std::uint8_t limbPairIndex = 0u;
    int8_t side = 0;
};
