#pragma once

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

// Settings for the coherent botanical environmental foundation. Existing
// scene climate/hydrology/terrain fields remain authoritative; this struct
// lets the botanical layer sample consistent moisture/water/suitability
// values and provides a standalone deterministic fallback field.
struct BotanicalEnvironmentalSettings {
    float sizeMeters = 8192.0f;
    std::uint32_t seed = 1u;
    float baseElevationMeters = 120.0f;
    float reliefMeters = 420.0f;
    float waterLevelMeters = 30.0f;
    float baseTemperatureC = 18.0f;
    float temperatureGradientX = -0.00015f; // deg C per metre
    float temperatureGradientZ = 0.00008f;
    float elevationLapseCPerKm = 6.0f;
    float basePrecipitationMm = 720.0f;
    float orographicPrecipitation = 0.35f;
    float prevailingWindDirectionDeg = 220.0f;
    float windSpeedMps = 6.0f;
    float weatherIntensity = 0.35f;
    float baseSoilMoisture = 0.15f;
    float baseSoilDepth = 0.85f;
    float baseRockCoverage = 0.12f;
    float moistureDiffusion = 0.45f;
    float riverThreshold = 0.08f;
    float waterProximityRangeMeters = 250.0f;
    float seasonProgress = 0.35f;

    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
};
