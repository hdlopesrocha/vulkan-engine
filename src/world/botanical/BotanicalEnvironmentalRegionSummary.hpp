#pragma once

#include <cstdint>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/botanical/BotanicalClimateZone.hpp"
#include "src/world/botanical/BotanicalSoilType.hpp"

// Compact regional climate/hydrology summary suitable for hierarchical world
// caches and serialized diagnostics. Means are derived from deterministic
// bounded samples, not from a global simulation.
struct BotanicalEnvironmentalRegionSummary {
    bool valid = false;
    float minX = 0.0f;
    float minZ = 0.0f;
    float maxX = 0.0f;
    float maxZ = 0.0f;
    float seasonProgress = 0.35f;
    std::uint32_t sampleCount = 0u;
    std::uint32_t dominantWatershedId = 0u;

    float meanElevationMeters = 0.0f;
    float meanTemperatureC = 0.0f;
    float meanPrecipitationMmPerYear = 0.0f;
    float meanHumidity = 0.0f;
    float meanSoilMoisture = 0.0f;
    float meanRunoff = 0.0f;
    float meanFlowAccumulation = 0.0f;
    float meanVegetationSuitability = 0.0f;
    float maxDroughtStress = 0.0f;
    float maxFloodStress = 0.0f;

    BotanicalClimateZone dominantClimate = BotanicalClimateZone::Temperate;
    BotanicalSoilType dominantSoil = BotanicalSoilType::Loam;

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
};
