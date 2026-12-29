#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/botanical/BotanicalRootModel.hpp"
#include "src/world/botanical/BotanicalRootOrder.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"

// Species-specific root-system profile. Separate shallow/lateral and deep
// anchor distributions, branching, soil/moisture response, surface exposure
// and fine-root aggregation controls.
struct BotanicalRootProfile {
    std::string speciesId;
    std::string scientificName;
    tree::TreeSpeciesId legacySpecies = tree::TreeSpeciesId::GenericBroadleaf;
    BotanicalRootModel model = BotanicalRootModel::Generic;
    std::string outerMaterialProfile;
    std::string exposedMaterialProfile;

    float lateralSpread = 1.0f;
    float maxDepth = 0.65f;
    float shallowFraction = 0.65f;
    float structuralRadiusRatio = 0.55f;
    float taper = 0.72f;
    float tortuosity = 0.25f;
    float lateralAngleDeg = 68.0f;
    float branchingAngleDeg = 42.0f;
    int primaryCount = 6;
    int secondaryCount = 3;
    int tertiaryCount = 2;
    float gravitropism = 0.55f;
    float hydrotropism = 0.25f;
    float soilResistanceResponse = 0.35f;
    float obstacleAvoidance = 0.75f;
    float surfaceExposure = 0.25f;
    float surfaceExposureSlopeThreshold = 0.22f;
    float moistureSeek = 0.30f;
    float fineRootDensity = 0.55f;
    float fineClusterRadius = 0.12f;
    float anchoringStrength = 0.55f;
    float damageResponse = 0.25f;
    float knotTendency = 0.10f;
    std::array<float, 5> stageScale{{0.34f, 0.62f, 1.0f, 1.12f, 1.22f}};

    bool validate(std::string* error = nullptr) const;
    void applyToTreeParameters(tree::TreeParameters& parameters) const;

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
};
