#pragma once

#include <glm/glm.hpp>

namespace tree {

// One foliage volume attached to a branch segment. The axes are unit vectors
// in the generator's normalized space; halfX/halfY/halfZ are half extents.
// ageTint/sunTint/leafShape/color are additive v2 botanical fields with safe
// defaults (color = zero means derive from the legacy tint palette).
struct FoliageCluster {
    glm::vec3 center{0.0f};
    glm::vec3 axisX{1.0f, 0.0f, 0.0f}; // along the branch
    glm::vec3 axisY{0.0f, 1.0f, 0.0f}; // across the leaf
    glm::vec3 axisZ{0.0f, 0.0f, 1.0f}; // leaf normal
    float     halfX = 0.1f;
    float     halfY = 0.06f;
    float     halfZ = 0.03f;
    float     tint = 0.5f; // 0..1 primary→secondary color blend
    float     ageTint = 0.5f; // 0 juvenile .. 1 mature/old leaf tone
    float     sunTint = 0.5f; // 0 inner/shadow .. 1 outer/sun tone
    int       season = -1;    // -1 inherit, else TreeSeason value
    int       leafShape = -1; // -1 inherit, else FoliageShape value
    glm::vec3 color{0.0f};    // explicit evaluated colour (0 = derive)
};

} // namespace tree
