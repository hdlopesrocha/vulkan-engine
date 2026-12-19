#pragma once

#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/SdfLowRankModel.hpp"
#include "src/geometry/octree/compression/SdfVolume.hpp"

// Adaptive-rank low-rank SDF compressor using deterministic symmetric SVD on
// the X-vs-(Y,Z) unfolding of a local volume.
class SdfLowRankCompressor {
public:
    static SdfLowRankModel encode(const SdfVolume& volume,
                                  const SdfCompressionConfig& config);
    static SdfVolume reconstruct(const SdfLowRankModel& model);
    static float evaluate(const SdfLowRankModel& model, const glm::vec3& local);
    static uint64_t memoryBytes(const SdfLowRankModel& model) {
        return model.memoryBytes();
    }
};
