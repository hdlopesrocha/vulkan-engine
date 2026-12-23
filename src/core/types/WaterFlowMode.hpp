#pragma once

#include <cstdint>
#include <string_view>

// Flow regime of a water layer. Still is the legacy wind-wave surface; River
// and Rapids add a dominant current with longitudinal chop and localized
// turbulence; Waterfall drives steep/vertical sheet flow with splash foam.
enum class WaterFlowMode : uint32_t {
    Still = 0,
    River = 1,
    Rapids = 2,
    Waterfall = 3,
};

inline constexpr const char* kWaterFlowModeNames[] = {
    "Still",
    "River",
    "Rapids",
    "Waterfall",
};

inline constexpr uint32_t kWaterFlowModeCount = 4u;

inline const char* waterFlowModeName(WaterFlowMode mode) {
    const uint32_t index = static_cast<uint32_t>(mode);
    return index < kWaterFlowModeCount ? kWaterFlowModeNames[index]
                                       : kWaterFlowModeNames[0];
}

inline WaterFlowMode waterFlowModeFromInt(int value) {
    if (value <= 0 || value >= static_cast<int>(kWaterFlowModeCount))
        return WaterFlowMode::Still;
    return static_cast<WaterFlowMode>(value);
}

inline WaterFlowMode waterFlowModeFromName(std::string_view value) {
    if (value == "1" || value == "river") return WaterFlowMode::River;
    if (value == "2" || value == "rapids") return WaterFlowMode::Rapids;
    if (value == "3" || value == "waterfall")
        return WaterFlowMode::Waterfall;
    return WaterFlowMode::Still;
}
