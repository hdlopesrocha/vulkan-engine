#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/botanical/BotanicalBranchLevel.hpp"
#include "src/world/botanical/BotanicalBranchLevelParameters.hpp"
#include "src/world/botanical/BotanicalBranchModel.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"

// Species branch-architecture profile. The model id selects genuinely distinct
// structural rules; the parameters provide bounded numeric ranges and
// per-level hierarchy controls.
struct BotanicalBranchProfile {
    std::string speciesId;
    std::string scientificName;
    tree::TreeSpeciesId legacySpecies = tree::TreeSpeciesId::GenericBroadleaf;
    BotanicalBranchModel model = BotanicalBranchModel::Generic;

    float trunkHeight = 1.15f;
    float trunkRadius = 0.045f;
    float trunkLean = 0.04f;
    float crownRadius = 0.85f;
    float crownHeight = 0.65f;
    float crownAsymmetry = 0.08f;
    float apicalDominance = 0.35f;
    bool axillaryBranching = true;
    bool whorled = false;
    int whorlSize = 0;
    float whorlSpacing = 0.12f;
    bool plagiotropic = false;
    bool acrotony = false;
    bool basitony = false;
    float suppression = 0.35f;
    float lightResponse = 0.55f;
    float waterResponse = 0.35f;
    float droopResponse = 0.0f;
    float twist = 0.0f;
    float knots = 0.12f;
    int maxTotalNodes = 2400;
    std::array<float, 5> stageOverallScale{{0.34f, 0.60f, 1.0f, 1.12f, 1.20f}};
    std::array<BotanicalBranchLevelParameters, kBotanicalBranchLevelCount>
        levels{};

    bool validate(std::string* error = nullptr) const;
    void applyToTreeParameters(tree::TreeParameters& parameters) const;

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
};
