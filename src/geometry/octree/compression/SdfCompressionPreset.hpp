#pragma once

#include <cstdint>

enum class SdfCompressionPreset : uint32_t {
    MaximumQuality = 0,
    Balanced = 1,
    MaximumCompression = 2,
    MaximumPerformance = 3,
    Custom = 4,
    Count = 5
};

inline constexpr uint32_t kSdfCompressionPresetCount =
    static_cast<uint32_t>(SdfCompressionPreset::Count);

const char* sdfCompressionPresetName(SdfCompressionPreset preset);
