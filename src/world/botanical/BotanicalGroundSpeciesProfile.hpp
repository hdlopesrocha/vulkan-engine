#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/botanical/BotanicalGroundCategory.hpp"
#include "src/world/botanical/BotanicalGroundEnvironment.hpp"
#include "src/world/botanical/BotanicalGroundSeasonState.hpp"

// Data-driven ground-cover species profile: identity, growth form/morphology,
// habitat tolerances, seasonal response, clumping/density and procedural
// material references. Kept separate from distribution parameters.
struct BotanicalGroundSpeciesProfile {
    std::string id;
    std::string scientificName;
    std::string commonName;
    std::string synonym;
    BotanicalGroundCategory category = BotanicalGroundCategory::Grasses;
    bool woody = false;
    bool evergreen = false;

    // Morphology.
    float heightMin = 0.15f;
    float heightMax = 0.45f;
    float spread = 0.25f;
    int stemsPerClump = 6;
    int leafCount = 8;
    float leafLength = 0.12f;
    float leafWidth = 0.015f;
    float leafAngleDeg = 45.0f;
    float droop = 0.35f;
    bool frondLike = false;
    bool scaleLike = false;
    bool needleLike = false;
    bool flowering = false;
    int petals = 5;
    float flowerDiameter = 0.015f;
    float flowerHeightFraction = 0.85f;
    glm::vec3 flowerColor{0.7f, 0.5f, 0.8f};
    glm::vec3 leafColor{0.25f, 0.42f, 0.15f};
    glm::vec3 dryColor{0.55f, 0.45f, 0.24f};
    glm::vec3 stemColor{0.32f, 0.38f, 0.18f};

    // Habitat suitability (continuous ranges).
    float moistureMin = 0.10f;
    float moisturePreferredMin = 0.25f;
    float moisturePreferredMax = 0.70f;
    float moistureMax = 0.90f;
    float sunMin = 0.15f;
    float sunPreferredMin = 0.40f;
    float sunPreferredMax = 1.0f;
    float sunMax = 1.0f;
    float shadeTolerance = 0.25f;
    float soilDepthMin = 0.05f;
    float rockTolerance = 0.25f;
    float slopeMax = 0.65f;
    float temperatureMinC = -4.0f;
    float temperaturePreferredMinC = 8.0f;
    float temperaturePreferredMaxC = 26.0f;
    float temperatureMaxC = 38.0f;
    float elevationMaxMeters = 1400.0f;
    float disturbanceTolerance = 0.35f;

    // Distribution and lifecycle.
    float density = 0.55f;
    float clumpRadius = 0.35f;
    float clumpStrength = 0.5f;
    float blueNoiseRadius = 0.18f;
    float springScale = 0.75f;
    float summerScale = 1.0f;
    float autumnScale = 0.82f;
    float winterScale = 0.35f;
    float floweringStart = 0.18f;
    float floweringEnd = 0.52f;
    float droughtDryness = 0.65f;
    float windFlexibility = 0.45f;
    float windFrequency = 2.5f;
    int lodMinDetail = 0;

    std::string materialProfile;
    std::string flowerMaterialProfile;

    bool validate(std::string* error = nullptr) const;
    float suitability(const BotanicalGroundEnvironment& environment) const;
    BotanicalGroundSeasonState seasonalState(float yearProgress,
                                              float soilMoisture) const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
};
