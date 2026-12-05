#pragma once

#include <glm/glm.hpp>

namespace treeimpostor {

// One tree placement resolved by findBiomeForests() and baked by bake()
// (see TreeImpostor.hpp). The generation selects which of the family's three
// variants is stamped at the spot.
struct Spot {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    float yaw = 0.0f;     // radians
    float scale = 1.0f;   // relative size variation (0.8..1.2)
    int material = -1;    // classified ground material at the spot
    int generation = 0;   // treebiome generation index (0..2)
};

} // namespace treeimpostor
