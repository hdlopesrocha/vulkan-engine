#pragma once

#include <cstdint>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/botanical/BotanicalBiome.hpp"
#include "src/world/botanical/BotanicalHabitatSample.hpp"
#include "src/world/botanical/BotanicalRegenerationStrategy.hpp"
#include "src/world/botanical/BotanicalStratum.hpp"

// Ecological trait overlay for existing botanical/ground species profiles.
// Morphology stays in those catalogues; this data holds habitat tolerances,
// life-history and succession traits (configurable approximations, with
// uncertainty documented rather than claimed as precise measurements).
struct BotanicalEcologicalProfile {
    std::string speciesId;
    std::string scientificName;
    BotanicalStratum stratum = BotanicalStratum::Herbaceous;
    BotanicalRegenerationStrategy regeneration =
        BotanicalRegenerationStrategy::Seed;
    BotanicalBiome typicalBiome = BotanicalBiome::MediterraneanWoodland;

    float temperatureMinC = -5.0f;
    float temperaturePreferredMinC = 8.0f;
    float temperaturePreferredMaxC = 24.0f;
    float temperatureMaxC = 36.0f;
    float precipitationMinMm = 250.0f;
    float precipitationPreferredMinMm = 450.0f;
    float precipitationPreferredMaxMm = 1100.0f;
    float precipitationMaxMm = 1800.0f;
    float moistureMin = 0.10f;
    float moisturePreferredMin = 0.25f;
    float moisturePreferredMax = 0.75f;
    float moistureMax = 0.95f;
    float soilDepthMin = 0.08f;
    float fertilityMin = 0.10f;
    float lightMin = 0.20f;
    float lightPreferredMin = 0.45f;
    float lightPreferredMax = 1.0f;
    float shadeTolerance = 0.35f;
    float elevationMaxMeters = 1300.0f;
    float slopeMax = 0.65f;
    float rockTolerance = 0.35f;
    float disturbanceTolerance = 0.35f;
    float droughtTolerance = 0.50f;
    float waterProximityPreference = 0.0f; // 0 dry .. 1 riparian
    float fireSensitivity = 0.45f;
    float windThrowRisk = 0.30f;
    float growthRate = 0.50f;
    float maturityYears = 25.0f;
    float matureHeightMeters = 8.0f;
    float matureCrownRadiusMeters = 2.5f;
    float baseDensity = 0.50f;
    float clumping = 0.45f;
    float litterProduction = 0.50f;
    float resproutProbability = 0.0f;
    float pioneerAffinity = 0.25f;
    float climaxAffinity = 0.30f;

    bool validate(std::string* error = nullptr) const;
    float suitability(const BotanicalHabitatSample& habitat) const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
};
