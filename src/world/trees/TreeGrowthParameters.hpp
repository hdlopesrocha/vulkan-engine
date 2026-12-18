#pragma once

#include <glm/glm.hpp>

#include "src/world/trees/TreeGrowthStrategy.hpp"

namespace tree {

// Strategy weights and fields consumed by TreeGenerator. Existing
// influence/kill/segment/upward controls stay in TreeParameters so legacy
// presets are compatible; the defaults here reduce exactly to the legacy
// Space Colonization direction (attractor pull + upward bias).
struct TreeGrowthParameters {
    TreeGrowthStrategy strategy = TreeGrowthStrategy::SpaceColonization;
    // Authoring defaults mirrored into the legacy TreeParameters fields by
    // applyTreeSpeciesProfile() (the generator reads the legacy fields so
    // existing presets and widget edits remain authoritative).
    float influenceRadius = 0.42f;
    float killRadius = 0.16f;
    float segmentLength = 0.15f;
    float upwardBias = 0.06f;
    glm::vec3 direction{0.0f, 1.0f, 0.0f};
    glm::vec3 speciesDirection{0.0f, 0.0f, 0.0f};

    float attractorWeight = 1.0f;
    float directionalWeight = 0.0f;
    float speciesDirectionWeight = 0.0f;
    float gravity = 0.0f;          // positive pulls down (-Y)
    float phototropism = 0.0f;     // weight of the sampled light field
    float competitionWeight = 0.0f;
    float environmentalSensitivity = 0.0f;

    bool operator==(const TreeGrowthParameters&) const = default;
};

} // namespace tree
