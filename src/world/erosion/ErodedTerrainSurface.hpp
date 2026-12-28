#pragma once

#include <cstddef>
#include <memory>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/erosion/ErosionField.hpp"
#include "src/world/terrain/TerrainColumnGrid.hpp"

// Conservative final terrain surface after deterministic landscape evolution.
// Wraps the selected terrain/geological surface, samples the ErosionField's
// evolved heights into one TerrainColumnGrid with recomputed conservative
// slope bounds, and forwards HeightFunction/SignedDistanceFunction so the
// existing octree/ray-marcher contract and safe marching bounds remain valid.
// The original HeightFunction is retained separately and is never mutated.
class ErodedTerrainSurface : public HeightFunction,
                            public SignedDistanceFunction {
public:
    ErodedTerrainSurface(
        std::shared_ptr<const HeightFunction> baseHeightFunction,
        std::shared_ptr<const SignedDistanceFunction> baseDistanceFunction,
        std::shared_ptr<const ErosionField> field,
        const BoundingBox& mapBounds, float columnStepMeters);

    float getHeightAt(float x, float z) const override;
    float distance(const glm::vec3& p) const override;
    bool isInfinite() const override;
    ContainmentType check(const BoundingCube& cube) const override;
    bool isContained(const BoundingCube& cube) const override;

    bool valid() const { return valid_; }
    bool hasBakedGrid() const { return !grid_.empty(); }
    const TerrainColumnGrid& grid() const { return grid_; }
    const std::shared_ptr<const ErosionField>& field() const {
        return field_;
    }
    const std::shared_ptr<const HeightFunction>& baseHeightFunction() const {
        return baseHeight_;
    }
    float maxBakedSlope() const { return grid_.globalMaxSlope(); }
    std::size_t gridNodeCount() const { return grid_.heights().size(); }
    std::size_t memoryBytes() const;

private:
    float evaluateHeight(float x, float z) const;

    std::shared_ptr<const HeightFunction> baseHeight_;
    std::shared_ptr<const SignedDistanceFunction> baseSdf_;
    std::shared_ptr<const ErosionField> field_;
    BoundingBox mapBounds_;
    TerrainColumnGrid grid_;
    float columnStep_ = 16.0f;
    bool valid_ = false;
};
