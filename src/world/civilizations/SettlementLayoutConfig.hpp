#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/SettlementLayoutStrategy.hpp"
#include "src/world/civilizations/SettlementTypologyChoice.hpp"

// Configurable settlement site/plot/orchestration policy. All lengths are
// world metres, slope ratios are dimensionless rise/run, angles are degrees,
// and weights are deterministic integer cycle repetitions. Every field is
// finite-validated by validate(); no threshold is silently lowered when a
// candidate fails.
struct SettlementLayoutConfig {
    SettlementLayoutStrategy strategy = SettlementLayoutStrategy::LinearVillage;

    // Deterministic road-frontage and plot-boundary sampling.
    double frontageSampleStepMeters = 2.0;
    double plotBoundarySampleStepMeters = 1.0;
    double boundaryToleranceMeters = 0.05;

    // Road clearance / setbacks. Plot frontage starts at road half-width +
    // shoulder + roadShoulderClearanceMeters; buildings additionally respect
    // frontageSetbackMeters behind that line and must fit the buildable inset
    // bounded by side/rear setbacks. Footprints also avoid the road surface,
    // shoulder and (when enabled) the resolved road influence corridor.
    double roadShoulderClearanceMeters = 0.5;
    bool rejectFootprintInRoadInfluence = true;
    double frontageSetbackMeters = 2.0;
    double sideSetbackMeters = 1.5;
    double rearSetbackMeters = 1.5;
    double minBuildingSeparationMeters = 3.0;

    // Plot subdivision dimensions and optional bounded irregularity.
    double minPlotFrontageMeters = 6.0;
    double targetPlotFrontageMeters = 12.0;
    double maxPlotFrontageMeters = 20.0;
    double plotFrontageIrregularity = 0.0; // fraction [0, 0.45]
    double minPlotDepthMeters = 8.0;
    double targetPlotDepthMeters = 16.0;
    double maxPlotDepthMeters = 30.0;
    double plotDepthIrregularity = 0.0; // fraction [0, 0.45]
    double minPlotAreaSquareMeters = 80.0;
    double minBuildableAreaSquareMeters = 20.0;
    double blockDepthMeters = 32.0; // automatic roadside strip depth

    // Terrain/buildability policy (EnvironmentalField units).
    double maxPlotSlopeRatio = 0.30;
    double maxBuildingSlopeRatio = 0.15;
    double maxPlotElevationRangeMeters = 12.0;
    double maxFootprintElevationRangeMeters = 2.5;
    double maxNormalVariationDegrees = 25.0;
    double maxRockExposure = 0.65;
    double minSoilDepthMeters = 0.10;
    bool forbidBedrockSoil = false;
    bool rejectWaterBodies = true;
    double minWaterDistanceMeters = 10.0;
    double maxFloodSusceptibility = 0.60;
    double maxWetlandSuitability = 0.60;
    double minElevationAboveWaterMeters = 0.50;
    bool requireHydrologyForWaterChecks = false;

    // A1 detail level (generator/SDF detail level, not a renderer/Octree LOD).
    int defaultDetailLevel = -1;

    // Deterministic spatial root grouping (A2 root groups).
    double rootGroupCellSizeMeters = 64.0;
    std::string rootLayerPrefix = "settlement-root";
    std::vector<std::string> rootLayerIds;

    // Explicit deterministic typology distribution. Empty is invalid; there
    // is no hidden fallback house.
    std::vector<SettlementTypologyChoice> typologyDistribution;

    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
