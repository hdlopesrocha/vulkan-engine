#pragma once

#include <array>

#include "src/geometry/materials/MaterialMixContributionCpu.hpp"

// Up to four normalized contributions produced by the two mixing levels. The
// cap matches the GPU shader's MaterialMixResult.
struct MaterialMixSampleCpu {
    std::array<MaterialMixContributionCpu, 4> contributions{};
    int count = 0;
};
