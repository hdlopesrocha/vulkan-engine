#pragma once

#include <cstdint>

#include "src/geometry/octree/compression/SdfCompressionAlgorithm.hpp"

struct SdfCompressionBenchmarkRow {
    SdfCompressionAlgorithm algorithm = SdfCompressionAlgorithm::Hybrid;
    uint64_t originalBytes = 0;
    uint64_t compressedBytes = 0;
    double compressionRatio = 1.0;
    uint32_t uniqueTemplates = 0;
    uint32_t instances = 0;
    uint32_t symbolReuse = 0;
    float maxSdfError = 0.0f;
    float rmsSdfError = 0.0f;
    float maxSurfaceDisplacement = 0.0f;
    float maxNormalDeviationDegrees = 0.0f;
    float gpuEvalCost = 1.0f;
    double cpuTimeMs = 0.0;
};
