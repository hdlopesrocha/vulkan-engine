#pragma once

#include <array>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/weather/WeatherPreset.hpp"

// Deterministic weather scheduling parameters and preset probabilities for one
// climate phase (or the profile-wide default). `presetProbabilities` is indexed
// by weather::Preset. Durations are in simulated minutes.
struct WeatherDistribution {
    std::array<float, static_cast<size_t>(weather::Preset::Count)>
        presetProbabilities{{0.30f, 0.35f, 0.15f, 0.10f, 0.04f, 0.04f, 0.02f}};
    float minDurationMinutes = 30.0f;
    float maxDurationMinutes = 180.0f;
    float changeProbability = 0.65f;
    float transitionSeconds = 2.0f;
    float minRainIntensity = 0.15f;
    float maxRainIntensity = 1.0f;
    float minSnowIntensity = 0.15f;
    float maxSnowIntensity = 1.0f;
    float windGustStrength = 1.0f;
    float humidityChange = 0.08f;
    float temperatureVariationC = 2.0f;

    bool validate(std::string* error = nullptr) const;
    float probability(weather::Preset preset) const;
    float probabilitySum() const;
    geojson::Value toJson() const;
    static bool fromJson(const geojson::Value& node,
                         WeatherDistribution& out,
                         std::string* error = nullptr);
};
