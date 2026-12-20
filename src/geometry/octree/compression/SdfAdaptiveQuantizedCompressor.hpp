#pragma once

#include "src/geometry/octree/compression/SdfAdaptiveQuantizedModel.hpp"
#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/SdfVolume.hpp"

// Adaptive precision uniform SDF lattice quantization.
class SdfAdaptiveQuantizedCompressor {
public:
    static SdfAdaptiveQuantizedModel encode(const SdfVolume& volume,
                                            const SdfCompressionConfig& config);
    static SdfVolume reconstruct(const SdfAdaptiveQuantizedModel& model);
    static float evaluate(const SdfAdaptiveQuantizedModel& model,
                          const glm::vec3& local);
    static uint32_t decodeCode(const SdfAdaptiveQuantizedModel& model,
                               size_t sampleIndex);
    static uint64_t memoryBytes(const SdfAdaptiveQuantizedModel& model) {
        return model.memoryBytes();
    }
};
