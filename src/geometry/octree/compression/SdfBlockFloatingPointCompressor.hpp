#pragma once

#include "src/geometry/octree/compression/SdfBlockFloatingPointModel.hpp"
#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/SdfVolume.hpp"

// Block Floating Point compressor with per-block shared scale/exponent and
// adaptive 8/16-bit mantissa selection driven by the requested error bound.
class SdfBlockFloatingPointCompressor {
public:
    static SdfBlockFloatingPointModel encode(const SdfVolume& volume,
                                             const SdfCompressionConfig& config);
    static SdfVolume reconstruct(const SdfBlockFloatingPointModel& model);
    static float evaluate(const SdfBlockFloatingPointModel& model,
                          const glm::vec3& local);
    static uint64_t memoryBytes(const SdfBlockFloatingPointModel& model) {
        return model.memoryBytes();
    }
};
