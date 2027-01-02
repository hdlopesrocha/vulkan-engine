#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/SettlementBuildabilityStatus.hpp"
#include "src/world/civilizations/SettlementLayoutDiagnostic.hpp"

// Authoritative terrain-suitability summary produced from existing
// EnvironmentalField samples at the frontage, centre, footprint corners and
// intermediate points. Missing optional hydrology is recorded explicitly
// (`hydrologyAvailable == false`, `waterCheckFallback == true`) instead of
// being treated as zero risk; exact failing constraint code is stored in
// `failingConstraint` and in the diagnostics.
struct SettlementTerrainSuitability {
    SettlementBuildabilityStatus status =
        SettlementBuildabilityStatus::Rejected;
    int sampleCount = 0;
    double minElevationMeters = 0.0;
    double maxElevationMeters = 0.0;
    double elevationRangeMeters = 0.0;
    double maxSlopeRatio = 0.0;
    double meanSlopeRatio = 0.0;
    double maxNormalVariationDegrees = 0.0;
    double maxCurvaturePerMeter = 0.0;
    double maxRidgeScore = 0.0;
    double maxValleyScore = 0.0;
    double meanMoisture = 0.0;
    double maxRockExposure = 0.0;
    double minSoilDepthMeters = 0.0;
    int bedrockSampleCount = 0;
    bool hydrologyAvailable = false;
    bool waterCheckFallback = false;
    bool waterBodyDetected = false;
    bool floodOrWetlandDetected = false;
    double minWaterDistanceMeters = 0.0;
    double maxFloodSusceptibility = 0.0;
    double maxWetlandSuitability = 0.0;
    double minElevationAboveWaterMeters = 0.0;
    std::string failingConstraint;
    std::vector<SettlementLayoutDiagnostic> diagnostics;

    bool usable() const {
        return status != SettlementBuildabilityStatus::Rejected;
    }
    geojson::Value toJson() const;
};
