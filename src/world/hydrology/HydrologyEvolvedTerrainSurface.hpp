#pragma once

#include <cstddef>
#include <memory>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/hydrology/HydrologyEvolutionField.hpp"
#include "src/world/terrain/TerrainColumnGrid.hpp"

// Conservative HeightFunction/SignedDistanceFunction wrapper over an evolved
// hydrological landscape heightfield. Bakes final heights into one
// TerrainColumnGrid with conservative slope envelope/probe-radius distance
// (same ray-march-safe contract as OpenWorld/Geological/Eroded surfaces),
// retains original base surfaces separately and supports spatially limited
// regional grid rebuilds without octree reconstruction.
class HydrologyEvolvedTerrainSurface : public HeightFunction,
                                       public SignedDistanceFunction {
public:
    HydrologyEvolvedTerrainSurface(
        std::shared_ptr<const HeightFunction> baseHeightFunction,
        std::shared_ptr<const SignedDistanceFunction> baseDistanceFunction,
        std::shared_ptr<const HydrologyEvolutionField> field,
        const BoundingBox& mapBounds, float columnStepMeters);

    float getHeightAt(float x, float z) const override;
    float distance(const glm::vec3& p) const override;
    bool isInfinite() const override;
    ContainmentType check(const BoundingCube& cube) const override;
    bool isContained(const BoundingCube& cube) const override;

    bool valid() const { return valid_; }
    const std::shared_ptr<const HydrologyEvolutionField>& field() const {
        return field_;
    }
    const std::shared_ptr<const HeightFunction>& baseHeightFunction() const {
        return baseHeight_;
    }
    const TerrainColumnGrid& grid() const { return grid_; }
    float maxBakedSlope() const { return grid_.globalMaxSlope(); }
    bool rebuildRegion(float minX, float minZ, float maxX, float maxZ);
    std::size_t memoryBytes() const;

private:
    float clampHeight(float height) const;
    float evaluateHeight(float x, float z) const;

    std::shared_ptr<const HeightFunction> baseHeight_;
    std::shared_ptr<const SignedDistanceFunction> baseSdf_;
    std::shared_ptr<const HydrologyEvolutionField> field_;
    BoundingBox mapBounds_;
    TerrainColumnGrid grid_;
    float columnStep_ = 16.0f;
    bool valid_ = false;
};
