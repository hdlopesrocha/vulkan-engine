#pragma once

#include <glm/glm.hpp>

#include "src/world/trees/BotanicalFeatureType.hpp"
#include "src/world/trees/TreeSeason.hpp"

namespace tree {

// Species flower/fruit phenology and placement profile.
struct BotanicalFeatureProfile {
    bool flowersEnabled = false;
    bool fruitsEnabled = false;
    BotanicalFeatureType flowerType = BotanicalFeatureType::Blossom;
    BotanicalFeatureType fruitType = BotanicalFeatureType::Berry;
    glm::vec3 flowerColor{0.92f, 0.88f, 0.76f};
    glm::vec3 fruitColor{0.55f, 0.22f, 0.08f};
    float flowerSize = 0.65f;
    float fruitSize = 0.95f;
    float flowerDensity = 0.25f;
    float fruitDensity = 0.35f;
    float clusterRadius = 0.12f;
    float heightFraction = 0.55f;
    int maxFeatures = 32;
    TreeSeason flowerSeason = TreeSeason::Spring;
    TreeSeason fruitSeason = TreeSeason::Autumn;
    int matureAgeStage = 2; // Sapling=0 .. Ancient=4
    bool fruitPersists = false;
    bool dioecious = false;
    bool female = true;

    bool operator==(const BotanicalFeatureProfile&) const = default;
};

} // namespace tree
