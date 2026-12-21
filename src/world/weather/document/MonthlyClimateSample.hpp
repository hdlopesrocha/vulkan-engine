#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"

// One calendar-month climatology sample (January..December).
struct MonthlyClimateSample {
    int month = 1;
    float averageTemperatureC = 20.0f;
    float minTemperatureC = 15.0f;
    float maxTemperatureC = 25.0f;
    float precipitationMm = 50.0f;
    float rainyDays = 5.0f;
    float relativeHumidity = 0.60f;
    float cloudCoverage = 0.40f;
    float windSpeedMps = 4.0f;
    float windDirectionDeg = 0.0f;
    float stormProbability = 0.05f;
    float snowProbability = 0.0f;
    float frostProbability = 0.0f;
    float visibilityKm = 20.0f;

    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    static bool fromJson(const geojson::Value& node,
                         MonthlyClimateSample& out,
                         std::string* error = nullptr);
};
