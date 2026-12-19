#pragma once

#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/SdfErrorBounds.hpp"
#include "src/geometry/octree/compression/SdfVolume.hpp"

// Geometric error evaluation using actual reconstructed SDF samples:
// max/RMS error, surface-sensitive error, normal deviation, surface
// displacement and conservative ray-march stepping metadata.
class SdfErrorEvaluator {
public:
    static SdfErrorBounds evaluate(const SdfVolume& original,
                                   const SdfVolume& reconstructed,
                                   const SdfCompressionConfig& config,
                                   float characteristicScale = 1.0f);
    static bool withinTolerance(const SdfErrorBounds& bounds,
                                const SdfCompressionConfig& config);
    static float estimateLipschitz(const SdfVolume& volume,
                                   float characteristicScale = 1.0f);
    static float conservativeStep(float approximateDistance,
                                  float conservativeError,
                                  float lipschitzBound);
};
