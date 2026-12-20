#pragma once

#include <vector>

#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/SdfLorenzoModel.hpp"
#include "src/geometry/octree/compression/SdfVolume.hpp"

// 3D Lorenzo predictive lattice compressor with an error-scaled int16 residual
// stream. Direct GPU decoding replays the predictor; the automatic runtime
// selector may choose a predecoded dense lattice instead.
class SdfLorenzoCompressor {
public:
    static SdfLorenzoModel encode(const SdfVolume& volume,
                                  const SdfCompressionConfig& config);
    static SdfVolume reconstruct(const SdfLorenzoModel& model);
    static float evaluate(const SdfLorenzoModel& model, const glm::vec3& local);
    static uint64_t memoryBytes(const SdfLorenzoModel& model) {
        return model.memoryBytes();
    }
    static std::vector<float> decodeLattice(const SdfLorenzoModel& model);
};
