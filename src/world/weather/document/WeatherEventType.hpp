#pragma once

#include <string>

enum class WeatherEventType {
    Heatwave = 0, ColdWave, Drought, MonsoonRainfall, Thunderstorm, Lightning,
    DustStorm, Sandstorm, Blizzard, Hail, HeavyFog, Frost, Sleet, Count
};

inline constexpr const char* kWeatherEventTypeNames[] = {
    "Heatwave", "ColdWave", "Drought", "MonsoonRainfall", "Thunderstorm",
    "Lightning", "DustStorm", "Sandstorm", "Blizzard", "Hail", "HeavyFog",
    "Frost", "Sleet"};
inline constexpr int kWeatherEventTypeCount =
    static_cast<int>(WeatherEventType::Count);

const char* weatherEventTypeName(WeatherEventType value);
bool weatherEventTypeFromName(const std::string& name, WeatherEventType& out);
