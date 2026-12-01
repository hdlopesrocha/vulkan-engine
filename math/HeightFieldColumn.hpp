#pragma once
#include <glm/glm.hpp>

// Per-column sample of a heightfield: the surface height and unit normal at
// (x, z). Height and slope are the expensive part of a heightmap query and
// depend only on the column, so every 3D query along it can reuse the sample
// (see HeightFieldSurface / ShapeSdfCache::findColumn).
struct HeightFieldColumn {
    float height;
    glm::vec3 normal;
};
