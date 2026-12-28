#pragma once

#include <cstddef>
#include <memory>
#include <vector>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/linear/LinearFeatureNetwork.hpp"
#include "src/world/terrain/TerrainColumnGrid.hpp"

// Conservative final terrain surface after deterministic road/path cut-and-fill
// adaptation. It wraps the selected Classic/Fibonacci (and optional geological
// formation) surface, applies the network's cross-section height deltas, bakes
// one TerrainColumnGrid with recomputed conservative slope bounds, and
// implements HeightFunction/SignedDistanceFunction for the existing octree and
// ray-marcher contract. Terrain modification can be disabled by bypassing this
// wrapper; the network's road surface representation remains separate.
class RoadModifiedTerrainSurface : public HeightFunction,
                                   public SignedDistanceFunction {
public:
    RoadModifiedTerrainSurface(
        std::shared_ptr<const HeightFunction> baseHeightFunction,
        std::shared_ptr<const SignedDistanceFunction> baseDistanceFunction,
        std::shared_ptr<const LinearFeatureNetwork> network,
        const BoundingBox& mapBounds,
        float columnStepMeters);

    float getHeightAt(float x, float z) const override;
    float distance(const glm::vec3& p) const override;
    bool isInfinite() const override;
    ContainmentType check(const BoundingCube& cube) const override;
    bool isContained(const BoundingCube& cube) const override;

    bool valid() const { return valid_; }
    bool hasBakedGrid() const { return !grid_.empty(); }
    const TerrainColumnGrid& grid() const { return grid_; }
    const std::shared_ptr<const LinearFeatureNetwork>& network() const {
        return network_;
    }
    std::size_t memoryBytes() const;
    // Diagnostics for the last incremental network update.
    std::size_t lastUpdatedNodeCount() const { return lastUpdatedNodes_; }
    std::size_t gridNodeCount() const { return baseHeights_.size(); }

    // Spatially limited update after a road feature edit: only grid nodes in
    // the union of old/new network influence bounds are re-evaluated from the
    // cached base heights, then the conservative slope envelope is rebuilt.
    // Returns false when invalid or the network has no evaluable features.
    bool updateNetwork(std::shared_ptr<const LinearFeatureNetwork> network,
                       double* outUpdateMs = nullptr);

private:
    float evaluateBaseHeight(float x, float z) const;
    float evaluateSurfaceHeight(float x, float z, float baseHeight) const;

    std::shared_ptr<const HeightFunction> baseHeight_;
    std::shared_ptr<const SignedDistanceFunction> baseSdf_;
    std::shared_ptr<const LinearFeatureNetwork> network_;
    BoundingBox mapBounds_;
    TerrainColumnGrid grid_;
    std::vector<float> baseHeights_;
    float columnStep_ = 8.0f;
    std::size_t lastUpdatedNodes_ = 0;
    bool valid_ = false;
};
