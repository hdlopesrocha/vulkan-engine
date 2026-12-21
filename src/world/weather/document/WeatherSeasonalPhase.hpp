#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/weather/document/WeatherDistribution.hpp"
#include "src/world/weather/document/WeatherSeasonPhaseType.hpp"

// Named custom seasonal phase with date range, meteorological modifiers,
// weather-distribution override and a named seasonal palette reference.
struct WeatherSeasonalPhase {
    std::string name;
    WeatherSeasonPhaseType type = WeatherSeasonPhaseType::Transition;
    int startMonth = 1;
    int startDay = 1;
    int endMonth = 12;
    int endDay = 31;
    std::string paletteName;
    float temperatureOffsetC = 0.0f;
    float precipitationMultiplier = 1.0f;
    float humidityOffset = 0.0f;
    float cloudOffset = 0.0f;
    float windScale = 1.0f;
    float phaseTransitionDays = 7.0f;
    bool hasWeatherDistribution = false;
    WeatherDistribution weatherDistribution;
    float eventProbabilityScale = 1.0f;

    bool validate(std::string* error = nullptr) const;
    bool containsDate(int month, int day) const;
    geojson::Value toJson() const;
    static bool fromJson(const geojson::Value& node,
                         WeatherSeasonalPhase& out,
                         std::string* error = nullptr);
};
