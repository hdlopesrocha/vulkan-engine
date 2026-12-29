#pragma once

#include <cstddef>

#include <glm/glm.hpp>

#include "src/world/ecosystem/EcosystemStructuralLayer.hpp"
#include "src/world/vegetation/VegetationLayer.hpp"

// Result of evaluating one ecological species profile at a world position.
// Densities are expected local coverage in [0,1]; placementMultiplier is a
// relative ecological multiplier in [0,1] used on top of the existing Phase 3
// density/placement pipelines when both are active.
struct EcosystemSpeciesSample {
    bool valid = false;
    std::size_t speciesIndex = 0;
    int treeFamily = -1;
    VegetationLayer vegetationLayer = VegetationLayer::Grass;
    EcosystemStructuralLayer structuralLayer = EcosystemStructuralLayer::Ground;

    // Base continuous niche response in [0,1].
    float nicheSuitability = 0.0f;
    // Seasonal and succession-adjusted relative suitability in [0,1].
    float seasonalSuitability = 1.0f;
    float successionFactor = 1.0f;
    float competitionFactor = 1.0f;
    float disturbanceFactor = 1.0f;
    float canopyFactor = 1.0f;
    float seasonalFactor = 1.0f;
    float seasonalGroundFactor = 1.0f;
    float leafLoss = 0.0f;
    float droughtStress = 0.0f;

    // Final expected coverage after ecological interactions and configuration.
    float density = 0.0f;
    // Relative ecological multiplier after competition/succession/disturbance/
    // understory/seasonal terms (0..1), independent of profile.baseDensity.
    float placementMultiplier = 0.0f;
    float relativeSuitability = 0.0f;
    float scaleMultiplier = 1.0f;
    int recommendedGeneration = 0;
    glm::vec3 foliageTint{0.25f, 0.48f, 0.14f};
};
