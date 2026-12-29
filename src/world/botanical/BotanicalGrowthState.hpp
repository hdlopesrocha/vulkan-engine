#pragma once

#include <cstdint>

#include "src/world/botanical/BotanicalLifeStage.hpp"
#include "src/world/trees/species/TreeAgeStage.hpp"

// Evaluated continuous life-cycle state at one timestamp. Deterministic and
// derivable without simulating preceding frames.
struct BotanicalGrowthState {
    float development = 0.0f;         // normalized [0,1] lifetime
    float previewSeconds = 0.0f;      // artistic/playback timeline
    float referenceYears = 0.0f;      // approximate chronological reference
    BotanicalLifeStage lifeStage = BotanicalLifeStage::Seedling;
    tree::TreeAgeStage treeAgeStage = tree::TreeAgeStage::Sapling;

    float heightScale = 0.0f;
    float diameterScale = 0.0f;
    float structureScale = 0.0f;
    float rootScale = 0.0f;
    float branchEmergence = 0.0f;
    float foliageDensityScale = 0.0f;
    float foliageSizeScale = 0.0f;
    float foliageSeasonScale = 1.0f;
    float reproductiveMaturity = 0.0f;
    float flowerScale = 0.0f;
    float fruitScale = 0.0f;
    float rootSpreadScale = 0.0f;
    float rootDepthScale = 0.0f;
    float fineRootDensityScale = 0.0f;
    float environmentFactor = 1.0f;
    float seasonalFactor = 1.0f;
    float integrity = 1.0f;           // 1 healthy .. 0 heavily damaged
};
