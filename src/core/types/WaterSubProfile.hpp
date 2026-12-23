#pragma once

#include <cctype>
#include <cstdint>
#include <string_view>

// Optional refinement applied on top of a WaterEnvironmentProfile preset.
// Characteristics are shared across profiles where meaningful (for example
// Rocky/Sandy refine Coastal, Calm/Breeze/Strong refine lakes and seas,
// Mediterranean/Tropical/Cold refine sea profiles, Fast/ShallowRocky refine
// rivers). Default keeps the base profile unchanged.
enum class WaterSubProfile : uint32_t {
    Default = 0,
    Calm = 1,
    Rocky = 2,
    Sandy = 3,
    Exposed = 4,
    Sheltered = 5,
    Breeze = 6,
    Moderate = 7,
    Strong = 8,
    Mountain = 9,
    Reservoir = 10,
    Mediterranean = 11,
    Atlantic = 12,
    Inland = 13,
    Tropical = 14,
    Cold = 15,
    Northern = 16,
    Fast = 17,
    Wide = 18,
    ShallowRocky = 19,
    DeepSlow = 20,
    Cascade = 21,
    Plunge = 22,
};

inline constexpr const char* kWaterSubProfileNames[] = {
    "Default",
    "Calm",
    "Rocky",
    "Sandy",
    "Exposed",
    "Sheltered",
    "Breeze",
    "Moderate",
    "Strong",
    "Mountain",
    "Reservoir",
    "Mediterranean",
    "Atlantic",
    "Inland",
    "Tropical",
    "Cold",
    "Northern",
    "Fast",
    "Wide",
    "Shallow Rocky",
    "Deep Slow",
    "Cascade",
    "Plunge",
};

inline constexpr uint32_t kWaterSubProfileCount = 23u;

inline const char* waterSubProfileName(WaterSubProfile sub) {
    const uint32_t index = static_cast<uint32_t>(sub);
    return index < kWaterSubProfileCount ? kWaterSubProfileNames[index]
                                         : kWaterSubProfileNames[0];
}

inline WaterSubProfile waterSubProfileFromInt(int value) {
    if (value <= 0 || value >= static_cast<int>(kWaterSubProfileCount))
        return WaterSubProfile::Default;
    return static_cast<WaterSubProfile>(value);
}

inline WaterSubProfile waterSubProfileFromName(std::string_view value) {
    char lower[48] = {};
    const size_t n = value.size() < sizeof(lower) - 1 ? value.size()
                                                       : sizeof(lower) - 1;
    for (size_t i = 0; i < n; ++i) {
        const char c = static_cast<char>(
            std::tolower(static_cast<unsigned char>(value[i])));
        lower[i] = (c == '-' || c == ' ') ? '_' : c;
    }
    const std::string_view v(lower, n);
    if (v == "calm") return WaterSubProfile::Calm;
    if (v == "rocky") return WaterSubProfile::Rocky;
    if (v == "sandy" || v == "sand") return WaterSubProfile::Sandy;
    if (v == "exposed") return WaterSubProfile::Exposed;
    if (v == "sheltered") return WaterSubProfile::Sheltered;
    if (v == "breeze") return WaterSubProfile::Breeze;
    if (v == "moderate") return WaterSubProfile::Moderate;
    if (v == "strong") return WaterSubProfile::Strong;
    if (v == "mountain") return WaterSubProfile::Mountain;
    if (v == "reservoir") return WaterSubProfile::Reservoir;
    if (v == "mediterranean") return WaterSubProfile::Mediterranean;
    if (v == "atlantic") return WaterSubProfile::Atlantic;
    if (v == "inland") return WaterSubProfile::Inland;
    if (v == "tropical") return WaterSubProfile::Tropical;
    if (v == "cold") return WaterSubProfile::Cold;
    if (v == "northern") return WaterSubProfile::Northern;
    if (v == "fast") return WaterSubProfile::Fast;
    if (v == "wide") return WaterSubProfile::Wide;
    if (v == "shallow_rocky" || v == "shallowrocky" || v == "shallow")
        return WaterSubProfile::ShallowRocky;
    if (v == "deep_slow" || v == "deeplow" || v == "deepslow" || v == "slow")
        return WaterSubProfile::DeepSlow;
    if (v == "cascade") return WaterSubProfile::Cascade;
    if (v == "plunge") return WaterSubProfile::Plunge;
    return WaterSubProfile::Default;
}
