#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/botanical/BotanicalFlowerModel.hpp"
#include "src/world/botanical/BotanicalFruitModel.hpp"
#include "src/world/botanical/BotanicalReproductiveStage.hpp"
#include "src/world/botanical/BotanicalSeedModel.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"

// Species-specific reproductive morphology, seasonal calendar and procedural
// material references. Reuses existing tree::BotanicalFeatureProfile by
// mapping onto TreeParameters features; richer fields describe petals, fruit
// skin/spines, seeds and developmental timing.
struct BotanicalReproductiveProfile {
    std::string speciesId;
    std::string scientificName;
    tree::TreeSpeciesId legacySpecies = tree::TreeSpeciesId::GenericBroadleaf;

    BotanicalFlowerModel flowerModel = BotanicalFlowerModel::None;
    BotanicalFruitModel fruitModel = BotanicalFruitModel::None;
    BotanicalSeedModel seedModel = BotanicalSeedModel::None;

    int petalCount = 0;
    float petalSpreadDeg = 65.0f;
    float petalCurvature = 0.25f;
    bool flowerHanging = false;
    int flowerClusterCount = 1;
    float flowerDiameter = 0.018f;
    float flowerTranslucency = 0.25f;
    glm::vec3 flowerColor{0.92f, 0.90f, 0.80f};
    glm::vec3 flowerCenterColor{0.75f, 0.58f, 0.14f};

    float fruitDiameter = 0.025f;
    float fruitAspect = 1.0f;
    bool fruitHanging = false;
    bool spiny = false;
    float spineLength = 0.0f;
    int seedsPerFruit = 1;
    float seedSize = 0.010f;
    float fruitRoughness = 0.45f;
    float fruitWaxiness = 0.25f;
    float seedPodLength = 0.0f;
    glm::vec3 fruitGreenColor{0.30f, 0.42f, 0.12f};
    glm::vec3 fruitRipeningColor{0.68f, 0.46f, 0.14f};
    glm::vec3 fruitMatureColor{0.50f, 0.22f, 0.10f};
    glm::vec3 fruitDecayColor{0.24f, 0.18f, 0.12f};
    glm::vec3 seedColor{0.42f, 0.29f, 0.14f};

    float density = 0.45f;
    float heightFraction = 0.55f;
    int maxStructures = 96;
    float clusterRadius = 0.12f;
    bool persists = false;
    bool overwintering = false;

    // Seasonal calendar in normalized year [0,1).
    float budStart = 0.02f;
    float flowerStart = 0.12f;
    float flowerEnd = 0.26f;
    float fruitSetStart = 0.28f;
    float fruitDevelopStart = 0.36f;
    float matureStart = 0.70f;
    float seedMatureStart = 0.78f;
    float dropStart = 0.86f;
    float dropEnd = 0.96f;

    std::string materialProfile;
    std::string petalMaterialProfile;
    std::string seedMaterialProfile;

    bool validate(std::string* error = nullptr) const;
    BotanicalReproductiveStage stageAt(float yearProgress,
                                       float plantMaturity01 = 1.0f) const;
    float flowerScaleAt(float yearProgress) const;
    float fruitScaleAt(float yearProgress) const;
    float seedScaleAt(float yearProgress) const;
    glm::vec3 fruitColorAt(float yearProgress, float drying = 0.0f) const;
    void applyToTreeParameters(tree::TreeParameters& parameters) const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
};
