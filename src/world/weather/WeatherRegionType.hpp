#pragma once

#include <string>

// Editable weather-system types authored on the Weather Laboratory map.
// Additional pressure/front/wind/precipitation systems sum into the shared
// WeatherEvolution forcing; the strongest front/storm map into the renderer's
// world-space front/storm field.
enum class WeatherRegionType : int {
    HighPressure = 0,
    LowPressure,
    ColdFront,
    WarmFront,
    StationaryFront,
    OccludedFront,
    StormCell,
    ConvectiveCell,
    PrecipitationRegion,
    WindZone,
    Count
};

inline constexpr int kWeatherRegionTypeCount =
    static_cast<int>(WeatherRegionType::Count);

extern const char* const kWeatherRegionTypeNames[kWeatherRegionTypeCount];

const char* weatherRegionTypeName(WeatherRegionType type);
const char* weatherRegionTypeDisplayName(WeatherRegionType type);
bool weatherRegionTypeFromString(const std::string& text, WeatherRegionType& out);

inline bool weatherRegionIsFront(WeatherRegionType type) {
    return type == WeatherRegionType::ColdFront ||
           type == WeatherRegionType::WarmFront ||
           type == WeatherRegionType::StationaryFront ||
           type == WeatherRegionType::OccludedFront;
}
