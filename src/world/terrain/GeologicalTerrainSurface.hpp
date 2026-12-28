#pragma once

#include <cstddef>
#include <memory>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/GeologicalFormation.hpp"
#include "src/world/terrain/TerrainColumnGrid.hpp"

// Optional geological formation wrapper around the selected Classic fBM or
// Fibonacci Curves surface. When disabled it forwards every query to the base
// surface without allocation. When enabled it samples the base surface through
// the bounded bake-time horizontal warp, adds the multi-scale vertical
// geological formation offset, and bakes the final heights into one
// TerrainColumnGrid so the conservative slope envelope/SDF remains valid for
// every octree LOD.
class GeologicalTerrainSurface : public HeightFunction,
                                 public SignedDistanceFunction {
public:
    GeologicalTerrainSurface(
        std::shared_ptr<const HeightFunction> baseHeightFunction,
        std::shared_ptr<const SignedDistanceFunction> baseDistanceFunction,
        const BoundingBox& mapBounds,
        float columnStepMeters,
        const EnvironmentFieldConfig& environmentConfig);

    float getHeightAt(float x, float z) const override;
    float distance(const glm::vec3& p) const override;
    bool isInfinite() const override;
    ContainmentType check(const BoundingCube& cube) const override;
    bool isContained(const BoundingCube& cube) const override;

    bool valid() const { return valid_; }
    bool formationEnabled() const {
        return formation_ && formation_->config().enabled;
    }
    bool hasBakedGrid() const { return !grid_.empty(); }
    float maxBakedSlope() const { return grid_.globalMaxSlope(); }
    const TerrainColumnGrid& grid() const { return grid_; }
    const std::shared_ptr<const GeologicalFormation>& formation() const {
        return formation_;
    }
    const std::shared_ptr<const HeightFunction>& baseHeightFunction() const {
        return baseHeight_;
    }
    const std::shared_ptr<const SignedDistanceFunction>& baseDistanceFunction()
        const {
        return baseSdf_;
    }

    // Approximate bytes owned by this wrapper (final grid + formation object);
    // the wrapped base generator is existing terrain memory, not counted here.
    std::size_t memoryBytes() const;

private:
    bool bakeFinalGrid();
    float evaluateUnbakedHeight(float x, float z) const;

    std::shared_ptr<const HeightFunction> baseHeight_;
    std::shared_ptr<const SignedDistanceFunction> baseSdf_;
    std::shared_ptr<const GeologicalFormation> formation_;
    BoundingBox mapBounds_;
    TerrainColumnGrid grid_;
    float columnStep_ = 16.0f;
    bool valid_ = false;
};
