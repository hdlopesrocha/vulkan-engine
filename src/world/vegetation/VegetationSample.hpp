#pragma once

#include <glm/glm.hpp>

#include "src/world/vegetation/VegetationType.hpp"

struct ForestConfiguration;

// Material-driven vegetation result for one surface point. Densities are
// bounded per kind, not a normalized partition: a material can carry grass and
// some trees at the same time.
struct VegetationSample {
    // x = grass, y = bush, z = ground cover, w = trees.
    glm::vec4 density = glm::vec4(0.0f);
    float canopyCoverage = 0.0f;
    VegetationType dominantType = VegetationType::Grass;
    glm::vec3 tint = glm::vec3(1.0f);
    // Strongest tree-bearing group's forest configuration (null when the
    // mixed surface grows no trees).
    const ForestConfiguration* forest = nullptr;
};
