#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/weather/document/WeatherEventType.hpp"

// Optional special meteorological event (heatwave, storm, dust storm, ...).
// `probability` is the per-day trigger probability for deterministic event
// scheduling.
struct WeatherEventDefinition {
    WeatherEventType type = WeatherEventType::Heatwave;
    bool enabled = false;
    float probability = 0.0f;
    float minDurationHours = 2.0f;
    float maxDurationHours = 12.0f;
    float temperatureOffsetC = 0.0f;
    float humidityOffset = 0.0f;
    float windScale = 1.0f;
    float precipitationScale = 1.0f;
    float cloudOffset = 0.0f;
    float dustAmount = 0.0f;
    float snowScale = 1.0f;
    bool lightning = false;
    std::string description;

    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    static bool fromJson(const geojson::Value& node,
                         WeatherEventDefinition& out,
                         std::string* error = nullptr);
};
