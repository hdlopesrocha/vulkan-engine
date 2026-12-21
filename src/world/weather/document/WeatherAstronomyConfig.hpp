#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/weather/document/ClimateHemisphere.hpp"

// Astronomical location and solar-path configuration for a climate profile.
// `artisticOverride` optionally fixes daylight duration for fictional worlds
// while keeping the 24-simulated-hour day invariant.
struct WeatherAstronomyConfig {
    double latitudeDeg = 39.5;
    double longitudeDeg = -8.0;
    double elevationMeters = 120.0;
    ClimateHemisphere hemisphere = ClimateHemisphere::Northern;
    float atmosphericRefractionDeg = 0.833f;
    float civilTwilightDeg = -6.0f;
    float nauticalTwilightDeg = -12.0f;
    float astronomicalTwilightDeg = -18.0f;
    bool artisticOverride = false;
    float artificialDaylightHours = 12.0f;

    double effectiveLatitudeDeg() const;
    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    static bool fromJson(const geojson::Value& node,
                         WeatherAstronomyConfig& out,
                         std::string* error = nullptr);
};
