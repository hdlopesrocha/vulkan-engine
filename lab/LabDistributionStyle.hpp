#pragma once

#include <cstdint>

enum class LabDistributionStyle : uint32_t {
    Smooth = 0,
    Organic = 1,
    Sharp = 2,
    NoiseDriven = 3,
    Count,
};

inline constexpr uint32_t kLabDistributionStyleCount =
    static_cast<uint32_t>(LabDistributionStyle::Count);
const char* labDistributionStyleName(LabDistributionStyle style);
