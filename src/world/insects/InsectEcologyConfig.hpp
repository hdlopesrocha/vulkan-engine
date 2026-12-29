#pragma once

#include <array>
#include <cstdint>

#include "src/core/io/GeoJsonValue.hpp"

// Scene-local persistent insect/pollinator/soil/fungal ecology configuration,
// serialized under terrainConfiguration.insectEcology. Default disabled for
// exact legacy parity.
struct InsectEcologyConfig {
    bool enabled = false;
    std::uint32_t seed = 0x494E5345u; // "INSE"

    float resolutionMeters = 64.0f;
    float regionSizeMeters = 512.0f;
    double timeStepYears = 1.0 / 24.0;
    float initialSimulationYears = 0.0f;
    float simulationSpeed = 1.0f;
    float runtimeTimeScale = 0.05f;

    float pollinatorDensity = 1.0f;
    float insectPopulationScale = 1.0f;
    float colonyDensity = 1.0f;
    float soilActivityScale = 1.0f;
    float decompositionScale = 1.0f;
    float herbivoryScale = 1.0f;
    float fungalActivityScale = 1.0f;
    float mycorrhizalNetworkScale = 1.0f;

    bool movementEnabled = true;
    bool pollinationEnabled = true;
    bool pollinationGating = true;
    bool coloniesEnabled = true;
    bool soilProcessesEnabled = true;
    bool mycorrhizalEnabled = true;
    bool foodWebEnabled = true;

    int maxIndividuals = 1200;
    int maxColonies = 128;
    int maxPopulations = 2000;
    int maxNetworkNodes = 1200;
    int maxNetworkEdges = 4000;

    float flowerUpdateIntervalYears = 0.05f;
    float soilUpdateIntervalYears = 0.10f;
    float networkUpdateIntervalYears = 0.10f;

    bool hierarchicalSimulation = true;
    float detailedRadiusMeters = 512.0f;
    float cohortRadiusMeters = 1536.0f;
    float detailCenterX = 0.0f;
    float detailCenterZ = 0.0f;

    int renderQuality = 1;
    float nearLodDistanceMeters = 40.0f;
    float farLodDistanceMeters = 180.0f;
    int maxRenderBodies = 600;

    float climateResponse = 1.0f;
    float climateTemperatureOffsetC = 0.0f;
    float climatePrecipitationScale = 1.0f;
    float climateMoistureScale = 1.0f;
    float climateDroughtStress = 0.0f;

    std::uint32_t enabledSpeciesMask = 0xFFFFFFFFu;
    std::array<float, 32> speciesPopulationScale{};

    InsectEcologyConfig();

    void sanitize();
    double effectiveTimeStepYears() const;
    geojson::Value toJson() const;
    void fromJson(const geojson::Value& node);
};
