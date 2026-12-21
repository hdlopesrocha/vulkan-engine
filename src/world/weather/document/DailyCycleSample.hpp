#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/weather/document/DailyCyclePhase.hpp"

// Authored sample of the continuous daily meteorological cycle.
struct DailyCycleSample {
    DailyCyclePhase phase = DailyCyclePhase::Night;
    float hour = 0.0f; // [0,24)
    float temperatureOffsetC = 0.0f;
    float humidityOffset = 0.0f;
    float windSpeedScale = 1.0f;
    float cloudOffset = 0.0f;
    float precipitationScale = 1.0f;

    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    static bool fromJson(const geojson::Value& node,
                         DailyCycleSample& out,
                         std::string* error = nullptr);
};
