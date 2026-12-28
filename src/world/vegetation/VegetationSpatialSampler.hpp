#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/vegetation/VegetationDensityField.hpp"
#include "src/world/vegetation/VegetationPlacementPoint.hpp"

// Deterministic world-cell placement kernel with density-dependent occupancy,
// coherent clearings from VegetationDensityField and mutual exclusion within
// the profile's minimum spacing. Every cell is owned by exact world coordinates
// (floor division, including negative coordinates), and acceptance inspects
// only a fixed neighbourhood of cells, so adjacent chunks produce identical
// points independently of iteration order, thread scheduling or chunk history.
class VegetationSpatialSampler {
public:
    // Effective spacing = max(config.minimumSpacingMeters, profile.minSpacing).
    static float spacingFor(const VegetationDensityField& field,
                            std::size_t profileIndex);
    // Cell edge length used by the sampler for one profile.
    static float cellSizeFor(const VegetationDensityField& field,
                             std::size_t profileIndex);
    // Room-style floor ownership cell for any world position.
    static glm::ivec2 ownerCell(const glm::vec2& position, float cellSize);

    // Generates deterministic accepted points whose positions lie in the
    // half-open region [minX, maxX) x [minZ, maxZ). `maxPoints == 0` returns
    // every accepted point; a positive cap deterministically strides the sorted
    // result for previews. Results are sorted by (cellZ, cellX).
    static std::vector<VegetationPlacementPoint> generateRegion(
        const VegetationDensityField& field, std::size_t profileIndex,
        const glm::vec2& minXZ, const glm::vec2& maxXZ,
        std::size_t maxPoints = 0);
};
