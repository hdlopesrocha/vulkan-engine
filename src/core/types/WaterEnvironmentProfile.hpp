#pragma once

#include <cctype>
#include <cstdint>
#include <string_view>

// Per-layer water environment profile. A profile is a coherent preset for the
// complete water behaviour (wave spectrum, shoreline physics, optics, foam,
// flow and weather response); selecting one in WaterWidget loads that preset
// and every value remains editable afterwards (Custom).
enum class WaterEnvironmentProfile : uint32_t {
    Custom = 0,
    Coastal = 1,
    CalmLake = 2,
    WindyLake = 3,
    OpenOcean = 4,
    CalmSea = 5,
    RoughSea = 6,
    StormySea = 7,
    River = 8,
    MountainStream = 9,
    Estuary = 10,
    Lagoon = 11,
    Rapids = 12,
    Waterfall = 13,
};

inline constexpr const char* kWaterEnvironmentProfileNames[] = {
    "Custom",
    "Coastal",
    "Calm Lake",
    "Windy Lake",
    "Open Ocean",
    "Calm Sea",
    "Rough Sea",
    "Stormy Sea",
    "River",
    "Mountain Stream",
    "Estuary",
    "Lagoon",
    "Rapids",
    "Waterfall",
};

inline constexpr uint32_t kWaterEnvironmentProfileCount = 14u;

inline const char* waterEnvironmentProfileName(WaterEnvironmentProfile profile) {
    const uint32_t index = static_cast<uint32_t>(profile);
    return index < kWaterEnvironmentProfileCount
        ? kWaterEnvironmentProfileNames[index]
        : kWaterEnvironmentProfileNames[0];
}

inline WaterEnvironmentProfile waterEnvironmentProfileFromInt(int value) {
    if (value <= 0 || value >= static_cast<int>(kWaterEnvironmentProfileCount))
        return WaterEnvironmentProfile::Custom;
    return static_cast<WaterEnvironmentProfile>(value);
}

// Case-insensitive parse of display names, enum tokens and a few short aliases.
inline WaterEnvironmentProfile waterEnvironmentProfileFromName(
    std::string_view value) {
    char lower[48] = {};
    const size_t n = value.size() < sizeof(lower) - 1 ? value.size()
                                                       : sizeof(lower) - 1;
    for (size_t i = 0; i < n; ++i) {
        const char c = static_cast<char>(
            std::tolower(static_cast<unsigned char>(value[i])));
        lower[i] = (c == '-' || c == ' ') ? '_' : c;
    }
    const std::string_view v(lower, n);
    if (v == "custom") return WaterEnvironmentProfile::Custom;
    if (v == "coastal" || v == "coast" || v == "beach")
        return WaterEnvironmentProfile::Coastal;
    if (v == "calm_lake" || v == "calmlake" || v == "lake")
        return WaterEnvironmentProfile::CalmLake;
    if (v == "windy_lake" || v == "windylake")
        return WaterEnvironmentProfile::WindyLake;
    if (v == "open_ocean" || v == "opencean" || v == "ocean")
        return WaterEnvironmentProfile::OpenOcean;
    if (v == "calm_sea" || v == "calmsea")
        return WaterEnvironmentProfile::CalmSea;
    if (v == "rough_sea" || v == "roughsea")
        return WaterEnvironmentProfile::RoughSea;
    if (v == "stormy_sea" || v == "stormysea" || v == "storm")
        return WaterEnvironmentProfile::StormySea;
    if (v == "river") return WaterEnvironmentProfile::River;
    if (v == "mountain_stream" || v == "mountainstream" || v == "stream")
        return WaterEnvironmentProfile::MountainStream;
    if (v == "estuary" || v == "bay") return WaterEnvironmentProfile::Estuary;
    if (v == "lagoon") return WaterEnvironmentProfile::Lagoon;
    if (v == "rapids") return WaterEnvironmentProfile::Rapids;
    if (v == "waterfall" || v == "falls")
        return WaterEnvironmentProfile::Waterfall;
    return WaterEnvironmentProfile::Custom;
}
