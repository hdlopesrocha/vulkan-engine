#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include <glm/glm.hpp>

#include "src/world/ecosystem/EcosystemBiome.hpp"
#include "src/world/ecosystem/EcosystemStructuralLayer.hpp"
#include "src/world/ecosystem/EcosystemSuccessionStage.hpp"

// World-space ecosystem sample at one point. This is a compact aggregate
// representation: it describes the ecological community, structure, forest
// floor, disturbance and staged soil/root effects rather than individual
// organisms. All values are deterministic procedural approximations.
struct EcosystemSample {
    bool valid = false;
    float elevationMeters = 0.0f;
    float heightAboveWaterMeters = 0.0f;
    float slope = 0.0f;
    float temperatureC = 0.0f;
    float precipitationMmPerYear = 0.0f;
    float moisture = 0.0f;
    float windExposure = 0.0f;
    float solarExposure = 0.0f;
    float waterProximity = 0.0f;
    float wetlandInfluence = 0.0f;
    float soilMoisture = 0.0f;
    float soilFertility = 0.0f;

    // Vertical forest structure.
    float canopyCoverage = 0.0f;
    float canopyHeightMeters = 0.0f;
    float understoryLight = 1.0f;
    std::array<float, kEcosystemStructuralLayerCount> structuralCoverage{};
    float shrubCoverage = 0.0f;
    float grassCoverage = 0.0f;
    float groundCoverage = 0.0f;

    // Competition, succession and disturbance.
    float competitionPressure = 0.0f;
    float successionProgress = 0.0f;
    EcosystemSuccessionStage successionStage =
        EcosystemSuccessionStage::BareGround;
    float disturbanceHistory = 0.0f;
    float disturbanceAgeYears = 0.0f;
    float recoveryFactor = 1.0f;
    float speciesDiversity = 0.0f;
    float effectiveSpeciesCount = 0.0f;
    std::uint8_t dominantSpecies = 0;
    float dominantSpeciesSuitability = 0.0f;

    // Continuous community composition.
    std::uint8_t dominantBiome = 0;
    std::array<float, kEcosystemBiomeCount> biomeWeights{};

    // Forest floor and natural clearing cover fractions.
    float leafLitterCoverage = 0.0f;
    float deadwoodCoverage = 0.0f;
    float mossCoverage = 0.0f;
    float fernCoverage = 0.0f;
    float exposedSoilCoverage = 0.0f;
    float rockCoverage = 0.0f;
    float clearingFraction = 0.0f;

    // Staged root/soil and canopy effects (outputs; never written back into the
    // source ClimateField/HydrologyField/ErosionField).
    float rootCohesion = 0.0f;
    float runoffReduction = 0.0f;
    float organicSoil = 0.0f;
    float canopyShade = 0.0f;
    float soilMoistureRetention = 0.0f;
    float erosionResistanceModifier = 0.0f;

    // Seasonal response fields (updated by query without a field rebake).
    float seasonalFactor = 1.0f;
    float seasonalGroundFactor = 1.0f;
    float droughtStress = 0.0f;
    float snowCoverage = 0.0f;
    float deciduousLeafLoss = 0.0f;
    glm::vec3 seasonalFoliageTint{0.25f, 0.48f, 0.14f};
};
