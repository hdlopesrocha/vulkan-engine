#pragma once

#include <cstddef>
#include <cstdint>

// Graceful degradation ladder driven by measured memory pressure, with upward
// transitions immediately applied and downward transitions held behind
// hysteresis to avoid oscillation.
enum class MemoryPressureLevel : std::uint8_t {
    Normal = 0,
    Elevated,
    High,
    Critical,
    Count
};

inline constexpr std::size_t kMemoryPressureLevelCount =
    static_cast<std::size_t>(MemoryPressureLevel::Count);

const char* memoryPressureLevelName(MemoryPressureLevel level);
const char* memoryPressureLevelKey(MemoryPressureLevel level);
