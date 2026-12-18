#pragma once

#include <glm/glm.hpp>

namespace tree {

// One foliage volume attached to a branch segment. The axes are unit vectors
// in the generator's normalized space; halfX/halfY/halfZ are half extents.
struct FoliageCluster {
    glm::vec3 center{0.0f};
    glm::vec3 axisX{1.0f, 0.0f, 0.0f}; // along the branch
    glm::vec3 axisY{0.0f, 1.0f, 0.0f}; // across the leaf
    glm::vec3 axisZ{0.0f, 0.0f, 1.0f}; // leaf normal
    float     halfX = 0.1f;
    float     halfY = 0.06f;
    float     halfZ = 0.03f;
    float     tint = 0.5f; // 0..1 primary→secondary color blend
};

} // namespace tree
