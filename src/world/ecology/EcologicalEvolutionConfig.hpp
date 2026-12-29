#pragma once

#include <cstdint>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/ecosystem/EcosystemDisturbanceType.hpp"
#include "src/world/ecosystem/EcosystemPreset.hpp"
#include "src/world/ecology/EcologicalInitialCondition.hpp"

// Persistent scene-local ecological evolution configuration, serialized as
// terrainConfiguration.ecologicalEvolution. Disabled by default so existing
// Phase 1--13 Open World rendering/placement behavior remains exact.
struct EcologicalEvolutionConfig {
    bool enabled = false;
    std::uint32_t seed = 0xEC014F14u; // "ECO14"
    EcosystemPreset preset = EcosystemPreset::TemperateMixedForest;
    EcologicalInitialCondition initialCondition =
        EcologicalInitialCondition::YoungWoodland;
    EcosystemDisturbanceType disturbanceType =
        EcosystemDisturbanceType::Windthrow;
    bool fireEnabled = false;
    bool autoDisturbance = false;

    float resolutionMeters = 64.0f;
    float simulationYears = 120.0f;
    double timeStepYears = 5.0;
    int maxSteps = 24;
    float simulationSpeed = 1.0f;

    // Process strengths (continuous bounded controls).
    float growthRate = 1.0f;
    float regenerationIntensity = 1.0f;
    float environmentalStress = 1.0f;
    float populationDensity = 1.0f;
    float disturbanceIntensity = 0.0f;
    float disturbanceYearFraction = 0.5f;
    float decompositionRate = 1.0f;
    float climateResponse = 1.0f;
    float seasonalAmplitude = 0.25f;
    bool recycleNutrients = true;
    // Phase 16: when enabled, insect/wind/self pollination strategies gate
    // seed production through EcologicalWorld pollination service. Default
    // false preserves exact Phase 10/14/15 autonomous reproduction.
    bool pollinationRequired = false;

    // Climate forcing (static offsets plus optional gradual drift per century).
    float climateTemperatureOffsetC = 0.0f;
    float climateTemperatureDriftCPerCentury = 0.0f;
    float climatePrecipitationScale = 1.0f;
    float climateMoistureScale = 1.0f;

    // Hierarchical representation controls.
    bool hierarchicalSimulation = true;
    float detailedRadiusMeters = 512.0f;
    float cohortRadiusMeters = 1536.0f;
    float detailCenterX = 0.0f;
    float detailCenterZ = 0.0f;
    int maxOrganisms = 8000;
    int maxCohorts = 30000;

    std::uint32_t enabledSpeciesMask = 0xFFFFFFFFu;

    void sanitize();
    int effectiveStepCount() const;
    double effectiveTimeStepYears() const;
    geojson::Value toJson() const;
    void fromJson(const geojson::Value& node);
};
