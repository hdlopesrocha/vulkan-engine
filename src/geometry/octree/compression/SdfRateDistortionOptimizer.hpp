#pragma once

#include <cstdint>
#include <vector>

#include "src/geometry/octree/compression/SdfCompressionCandidate.hpp"
#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/SdfCompressionStats.hpp"
#include "src/geometry/octree/compression/SdfVolume.hpp"

// Central representation selector: J = R + lambda * D + mu * C over measured
// cost, geometric distortion and GPU evaluation cost.
class SdfRateDistortionOptimizer {
public:
    static float regionAnalysisComplexity(const SdfVolume& volume,
                                          const SdfCompressionConfig& config);
    static bool withinErrorLimits(const SdfErrorBounds& bounds,
                                  const SdfCompressionConfig& config);
    static float normalizedDistortion(const SdfErrorBounds& bounds,
                                      const SdfCompressionConfig& config);
    static float evaluationCost(SdfRepresentationKind kind);
    // Relative memory-access pressure per evaluated sample (cache lines /
    // payload words touched). Used with config.memoryAccessWeight in score().
    static float memoryAccessCost(SdfRepresentationKind kind);
    static float score(const SdfCompressionCandidate& candidate,
                       const SdfCompressionConfig& config,
                       uint64_t originalBytes);
    static int select(const std::vector<SdfCompressionCandidate>& candidates,
                      const SdfCompressionConfig& config, uint64_t originalBytes,
                      bool allowNoSavings, bool* outRejectedForSavings = nullptr);
};
