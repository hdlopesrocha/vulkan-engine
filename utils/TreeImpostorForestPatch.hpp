#pragma once

#include <cstddef>

#include <glm/glm.hpp>

namespace treeimpostor {

// One cohesive forest patch: a cluster of spots inside a grass-biome region
// (see FamilyForest in TreeImpostorFamilyForest.hpp).
struct ForestPatch {
    glm::vec2 center{0.0f};   // world XZ centroid
    float centerHeight = 0.0f; // terrain height at the centroid
    float radius = 0.0f;      // world-space radius of the patch
    int material = -1;        // dominant grass material of the patch
    size_t cells = 0;         // coarse placement cells in the compact core
    size_t trees = 0;         // stamped instances assigned to the patch
    float meanScore = 0.0f;   // mean placement potential (diagnostics)
};

} // namespace treeimpostor
