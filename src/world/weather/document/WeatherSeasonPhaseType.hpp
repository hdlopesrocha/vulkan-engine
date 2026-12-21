#pragma once

#include <string>

enum class WeatherSeasonPhaseType {
    Wet = 0, Dry, Monsoon, PreMonsoon, PostMonsoon, Transition, Snow, Cold, Hot,
    Count
};

inline constexpr const char* kWeatherSeasonPhaseTypeNames[] = {
    "Wet", "Dry", "Monsoon", "PreMonsoon", "PostMonsoon", "Transition",
    "Snow", "Cold", "Hot"};
inline constexpr int kWeatherSeasonPhaseTypeCount =
    static_cast<int>(WeatherSeasonPhaseType::Count);

const char* weatherSeasonPhaseTypeName(WeatherSeasonPhaseType value);
bool weatherSeasonPhaseTypeFromName(const std::string& name,
                                   WeatherSeasonPhaseType& out);
