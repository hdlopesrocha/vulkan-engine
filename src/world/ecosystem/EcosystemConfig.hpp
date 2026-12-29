#pragma once

#include <cstdint>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/ecosystem/EcosystemDisturbanceType.hpp"
#include "src/world/ecosystem/EcosystemPreset.hpp"

// Scene-local deterministic ecosystem configuration. Disabled by default so
// every existing Open World scene keeps its previous placement/rendering
// behavior exactly. Serialized as terrainConfiguration.ecosystem.
struct EcosystemConfig {
    bool enabled = false;
    std::uint32_t seed = 0xEC0523A1u;
    EcosystemPreset preset = EcosystemPreset::TemperateMixedForest;
    float resolutionMeters = 64.0f;

    // Deterministic offline simulation controls.
    float simulationYears = 80.0f;
    float regenerationSpeed = 1.0f;
    float speciesDiversity = 0.70f;
    float competitionIntensity = 0.65f;
    float competitionRadiusMeters = 128.0f;
    float forestDensity = 1.0f;
    float canopyCoverage = 0.85f;
    float disturbanceIntensity = 0.15f;
    float seasonalResponse = 1.0f;
    float rootSoilInfluence = 0.50f;
    // -1 starts from bare ground; 0..5 overrides the initial succession stage.
    int initialSuccessionStage = -1;
    EcosystemDisturbanceType disturbanceType =
        EcosystemDisturbanceType::Windthrow;
    bool fireEnabled = false;
    // One-way bounded soil/root stage: affects subsequent ecosystem suitability
    // and placement modifiers, never mutates source climate/hydrology/erosion.
    bool rootSoilFeedback = true;
    // Bit i selects ecosystem species catalogue profile i.
    std::uint32_t enabledSpeciesMask = 0xFFFFFFFFu;

    // Clamps/repairs numeric fields; idempotent.
    void sanitize();

    // Scene terrainConfiguration `ecosystem` object codec.
    void fromJson(const geojson::Value& node);
    geojson::Value toJson() const;
};
