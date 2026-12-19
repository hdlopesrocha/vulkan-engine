#pragma once

#include <vector>

#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/SdfVolume.hpp"
#include "src/geometry/octree/compression/SdfWaveletModel.hpp"

// Multiresolution orthonormal 3D Haar wavelet compressor with sparse,
// zero-level-aware coefficient retention and progressive reconstruction.
class SdfWaveletCompressor {
public:
    static SdfWaveletModel encode(const SdfVolume& volume,
                                  const SdfCompressionConfig& config);
    static SdfVolume reconstruct(const SdfWaveletModel& model,
                                 int maxDetailLevel = -1);
    static float evaluate(const SdfWaveletModel& model, const glm::vec3& local,
                          int maxDetailLevel = -1);
    static int maxDetailLevel(const SdfWaveletModel& model) {
        return model.levels;
    }
    static uint64_t memoryBytes(const SdfWaveletModel& model) {
        return model.memoryBytes();
    }
};
