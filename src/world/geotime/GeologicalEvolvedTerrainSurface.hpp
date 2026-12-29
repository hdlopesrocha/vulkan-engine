#pragma once

#include <cstddef>
#include <memory>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/geotime/GeologicalState.hpp"
#include "src/world/terrain/TerrainColumnGrid.hpp"

// Conservative HeightFunction/SignedDistanceFunction wrapper over a simulated
// GeologicalState. It bakes the state's current height grid into one
// TerrainColumnGrid (same slope-envelope/ray-march contract as OpenWorld,
// GeologicalTerrainSurface and ErodedTerrainSurface), keeps the original base
// surface/Hash separate and supports spatially limited regional grid rebuilds
// via TerrainColumnGrid::replaceHeightsInRegion without rebuilding the octree
// or storing geological volumes in every node.
class GeologicalEvolvedTerrainSurface : public HeightFunction,
                                        public SignedDistanceFunction {
public:
    GeologicalEvolvedTerrainSurface(
        std::shared_ptr<const HeightFunction> baseHeightFunction,
        std::shared_ptr<const SignedDistanceFunction> baseDistanceFunction,
        std::shared_ptr<const GeologicalState> state,
        const BoundingBox& mapBounds, float columnStepMeters);

    float getHeightAt(float x, float z) const override;
    float distance(const glm::vec3& p) const override;
    bool isInfinite() const override;
    ContainmentType check(const BoundingCube& cube) const override;
    bool isContained(const BoundingCube& cube) const override;

    bool valid() const { return valid_; }
    const std::shared_ptr<const GeologicalState>& state() const {
        return state_;
    }
    const std::shared_ptr<const HeightFunction>& baseHeightFunction() const {
        return baseHeight_;
    }
    const TerrainColumnGrid& grid() const { return grid_; }
    float maxBakedSlope() const { return grid_.globalMaxSlope(); }

    // Incrementally resamples only the inclusive world XZ rectangle into the
    // baked grid and updates the conservative slope envelope locally.
    bool rebuildRegion(float minX, float minZ, float maxX, float maxZ);
    std::size_t memoryBytes() const;

private:
    float clampHeight(float height) const;
    float evaluateHeight(float x, float z) const;

    std::shared_ptr<const HeightFunction> baseHeight_;
    std::shared_ptr<const SignedDistanceFunction> baseSdf_;
    std::shared_ptr<const GeologicalState> state_;
    BoundingBox mapBounds_;
    TerrainColumnGrid grid_;
    float columnStep_ = 16.0f;
    bool valid_ = false;
};
