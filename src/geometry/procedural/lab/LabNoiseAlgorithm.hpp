#pragma once

#include <cstdint>

enum class LabNoiseAlgorithm : uint32_t {
    PerlinFbm = 0,
    Voronoi = 1,
    Wave = 2,
    Count,
};

inline constexpr uint32_t kLabNoiseAlgorithmCount =
    static_cast<uint32_t>(LabNoiseAlgorithm::Count);
const char* labNoiseAlgorithmName(LabNoiseAlgorithm algorithm);
