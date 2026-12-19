#pragma once

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/terrain/FibonacciCurveNetwork.hpp"
#include "src/world/terrain/FibonacciTerrainParameters.hpp"
#include "src/world/terrain/TerrainColumnGrid.hpp"

// Open World Fibonacci Curves terrain surface. It owns one deterministic
// FibonacciCurveNetwork and shares the map-bounded TerrainColumnGrid height/
// slope/SDF construction with OpenWorldSurface, so the same object drives
// terrain height queries, the watertight capped-cylinder SDF, water clipping
// and forest placement. Classic fBM lives independently in OpenWorldSurface;
// this class never evaluates fBM.
class FibonacciTerrainSurface : public HeightFunction,
                                public SignedDistanceFunction {
public:
    FibonacciTerrainSurface();
    explicit FibonacciTerrainSurface(
        const FibonacciTerrainParameters& parameters);
    // Map-bounded construction: bakes the top-surface column grid over
    // mapBounds XZ at columnStep spacing (parallelized across CPU threads)
    // plus the conservative slope envelope. A non-positive columnStep falls
    // back to parameters.columnSamplingResolution.
    FibonacciTerrainSurface(const FibonacciTerrainParameters& parameters,
                            const BoundingBox& mapBounds,
                            float columnStep = 16.0f);

    // SignedDistanceFunction over the map-bounded/heightfield terrain:
    // negative inside (below the surface), positive outside (above it).
    float distance(const glm::vec3& p) const override;
    bool isInfinite() const override { return true; }
    ContainmentType check(const BoundingCube& cube) const override;
    bool isContained(const BoundingCube& cube) const override;

    // Interpolated baked column height inside the map bounds; raw/finalized
    // curve terrain outside when unbounded or outside the baked rectangle.
    float getHeightAt(float x, float z) const override;

    const FibonacciTerrainParameters& parameters() const { return params_; }
    const FibonacciCurveNetwork& network() const { return network_; }
    bool hasBakedGrid() const { return !grid_.empty(); }
    float maxBakedSlope() const { return grid_.globalMaxSlope(); }

private:
    float openFieldMask(float x, float z) const;
    float finalizeTopHeight(float x, float z, float rawHeight) const;
    float fallbackSlopeBound() const;
    float computeFallbackSlopeBound() const;

    FibonacciTerrainParameters params_;
    FibonacciCurveNetwork network_;
    TerrainColumnGrid grid_;
    float fallbackSlopeBound_ = 4.0f;
};
