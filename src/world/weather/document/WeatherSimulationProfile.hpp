#pragma once

#include <cstdint>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"

// Profile-level simulation recommendations. Scene-level day duration and
// simulation speed are owned by WeatherSimulationConfig, not by the profile.
struct WeatherSimulationProfile {
    float fixedStepSeconds = 60.0f;
    float transitionSeconds = 2.0f;
    uint64_t defaultSeed = 12345ull;
    bool weatherAuto = true;
    bool astronomyAuto = true;

    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    static bool fromJson(const geojson::Value& node,
                         WeatherSimulationProfile& out,
                         std::string* error = nullptr);
};
