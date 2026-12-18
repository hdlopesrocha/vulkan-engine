#pragma once

#include <vector>

#include <glm/glm.hpp>

#include "src/world/vegetation/ForestConfiguration.hpp"
#include "src/world/vegetation/VegetationRule.hpp"

// Vegetation compatibility of one Material Group. The group id comes from
// MaterialMixLibrary; the rules are authored data, so new materials and
// vegetation types need no code change.
struct MaterialVegetationRules {
    uint32_t group = 0;
    std::vector<VegetationRule> rules;
    // Used when a rule of type Tree is active. `forest` may also describe the
    // understory balance for a non-tree group (canopy 0).
    ForestConfiguration forest;
    // Overall multipliers applied after the rules (0 disables).
    float grassScale = 1.0f;
    float bushScale = 1.0f;
    float groundScale = 1.0f;
    float treeScale = 1.0f;
    // Group-level tint multiplied into every spawned type.
    glm::vec3 tint = glm::vec3(1.0f);
};
