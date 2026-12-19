#pragma once

#include <vector>

#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/SdfFourierModel.hpp"
#include "src/geometry/octree/compression/SdfVolume.hpp"

// Local cosine-transform (DCT-II) SDF compressor with adaptive coefficient
// selection, error-driven retention and suitability scoring.
class SdfFourierCompressor {
public:
    static SdfFourierModel encode(const SdfVolume& volume,
                                  const SdfCompressionConfig& config);
    static SdfVolume reconstruct(const SdfFourierModel& model);
    static float evaluate(const SdfFourierModel& model, const glm::vec3& local);
    static float suitability(const SdfVolume& volume);
    static uint64_t memoryBytes(const SdfFourierModel& model) {
        return model.memoryBytes();
    }
};
