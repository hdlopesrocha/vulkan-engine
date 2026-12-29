#pragma once

#include <cstdint>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/botanical/BotanicalSoilType.hpp"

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

    // Climate / orographic controls.
    float latitudeDegrees = 38.7f;
    float baseTemperatureC = 18.0f;
    float temperatureGradientX = -0.00015f; // deg C per metre
    float temperatureGradientZ = 0.00008f;
    float elevationLapseCPerKm = 6.0f;
    float seasonalTemperatureAmplitudeC = 8.0f;
    float summerPeakSeason = 0.50f;
    float basePrecipitationMm = 720.0f;
    float seasonalPrecipitationAmplitude = 0.35f;
    float wetSeasonPeak = 0.00f;
    float seasonalMoistureAmplitude = 0.25f;
    float orographicPrecipitation = 0.35f;
    float regionalReliefDistanceMeters = 1800.0f;
    float prevailingWindDirectionDeg = 220.0f;
    float windSpeedMps = 6.0f;
    float weatherIntensity = 0.35f;
    float baseHumidity = 0.55f;
    float evaporationStrength = 0.35f;

    // Soil / runoff controls.
    BotanicalSoilType baseSoilType = BotanicalSoilType::Loam;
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
