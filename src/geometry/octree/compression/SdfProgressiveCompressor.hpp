#pragma once

#include "src/geometry/octree/compression/SdfProgressiveModel.hpp"
#include "src/geometry/octree/compression/SdfVolume.hpp"

// Builds and evaluates progressive base + quantized sparse residual layers.
class SdfProgressiveCompressor {
public:
    static SdfProgressiveModel encode(const SdfVolume& volume, int baseResolution,
                                      int levels, float maxError = 0.02f);
    static SdfVolume reconstruct(const SdfProgressiveModel& model, int maxLevel);
    static float evaluate(const SdfProgressiveModel& model, const glm::vec3& local,
                          int maxLevel);
    static int maxLevel(const SdfProgressiveModel& model) { return model.levels; }
    static uint64_t memoryBytes(const SdfProgressiveModel& model) {
        return model.memoryBytes();
    }
};
