#pragma once

#include <array>
#include <cstdint>

#include "src/core/io/GeoJsonValue.hpp"

// Scene-local persistent wildlife simulation configuration, serialized under
// terrainConfiguration.wildlife. Disabled by default for exact legacy parity.
struct WildlifeConfig {
    bool enabled = false;
    std::uint32_t seed = 0x57494C44u; // "WILD"

    float resolutionMeters = 64.0f;
    float regionSizeMeters = 512.0f;
    double timeStepYears = 1.0 / 12.0;
    float initialSimulationYears = 0.0f;
    float simulationSpeed = 1.0f;
    float runtimeTimeScale = 0.05f;
    float populationDensity = 1.0f;

    int maxIndividuals = 2000;
    int maxCohorts = 4000;
    int maxGroups = 256;

    bool hierarchicalSimulation = true;
    float detailedRadiusMeters = 512.0f;
    float cohortRadiusMeters = 1536.0f;
    float detailCenterX = 0.0f;
    float detailCenterZ = 0.0f;

    bool movementEnabled = true;
    bool reproductionEnabled = true;
    bool predatorPreyEnabled = true;
    bool migrationEnabled = true;

    float perceptionQuality = 1.0f;
    int renderQuality = 1;
    float nearLodDistanceMeters = 120.0f;
    float farLodDistanceMeters = 600.0f;
    int maxRenderBodies = 1200;

    float climateResponse = 1.0f;
    float climateTemperatureOffsetC = 0.0f;
    float climatePrecipitationScale = 1.0f;
    float climateMoistureScale = 1.0f;
    float climateDroughtStress = 0.0f;

    std::uint32_t enabledSpeciesMask = 0xFFFFFFFFu;
    std::array<float, 32> speciesPopulationScale{};

    WildlifeConfig();

    void sanitize();
    double effectiveTimeStepYears() const;
    geojson::Value toJson() const;
    void fromJson(const geojson::Value& node);
};
