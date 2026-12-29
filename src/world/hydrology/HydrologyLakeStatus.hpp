#pragma once

#include <cstdint>

enum class HydrologyLakeStatus : std::uint8_t {
    Lake = 0,
    Oxbow,
    Filling,
    Wetland,
    Drained,
    Filled,
    Count
};

inline const char* hydrologyLakeStatusName(HydrologyLakeStatus status) {
    switch (status) {
        case HydrologyLakeStatus::Lake: return "Lake";
        case HydrologyLakeStatus::Oxbow: return "Oxbow Lake";
        case HydrologyLakeStatus::Filling: return "Filling Lake";
        case HydrologyLakeStatus::Wetland: return "Wetland";
        case HydrologyLakeStatus::Drained: return "Drained";
        case HydrologyLakeStatus::Filled: return "Filled";
        default: return "?";
    }
}
