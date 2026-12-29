#pragma once

#include <cstdint>

// Deterministic river classification from Strahler order and contributing
// area; the values are descriptive thresholds, not simulated flow regimes.
enum class HydrologyChannelClass : std::uint8_t {
    HeadwaterStream = 0,
    Stream = 1,
    Tributary = 2,
    River = 3,
    MainRiver = 4,
    Distributary = 5,
    Count
};

const char* hydrologyChannelClassName(HydrologyChannelClass value);
