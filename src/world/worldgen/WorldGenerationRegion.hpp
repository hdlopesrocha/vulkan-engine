#pragma once

#include <cmath>

// Inclusive world-space XZ rectangle used for regional invalidation and chunk
// sampling. Coordinates are metres in the same space as the terrain/fields.
struct WorldGenerationRegion {
    float minX = -4096.0f;
    float minZ = -4096.0f;
    float maxX = 4096.0f;
    float maxZ = 4096.0f;

    bool valid() const {
        return std::isfinite(minX) && std::isfinite(minZ) &&
               std::isfinite(maxX) && std::isfinite(maxZ) &&
               maxX >= minX && maxZ >= minZ;
    }

    bool contains(float x, float z) const {
        return valid() && std::isfinite(x) && std::isfinite(z) &&
               x >= minX && x <= maxX && z >= minZ && z <= maxZ;
    }
};
