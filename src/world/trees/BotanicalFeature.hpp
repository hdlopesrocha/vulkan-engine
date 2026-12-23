#pragma once

#include <glm/glm.hpp>

#include "src/world/trees/BotanicalFeatureType.hpp"
#include "src/world/trees/TreeSeason.hpp"

namespace tree {

// One placed flower, fruit, pod, cone or catkin attached to the authored
// skeleton. Stored in .vktree v2 and exported as SDF proxies with material
// group metadata.
struct BotanicalFeature {
    BotanicalFeatureType type = BotanicalFeatureType::Berry;
    glm::vec3 center{0.0f};
    glm::vec3 axisX{1.0f, 0.0f, 0.0f};
    glm::vec3 axisY{0.0f, 1.0f, 0.0f};
    glm::vec3 axisZ{0.0f, 0.0f, 1.0f};
    float halfX = 0.02f;
    float halfY = 0.02f;
    float halfZ = 0.02f;
    glm::vec3 color{0.55f, 0.25f, 0.08f};
    TreeSeason season = TreeSeason::Summer;
    bool mature = true;
    bool isFlower = false;

    bool operator==(const BotanicalFeature&) const = default;
};

} // namespace tree
