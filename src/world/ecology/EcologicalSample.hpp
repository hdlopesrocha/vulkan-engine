#pragma once

#include <array>
#include <cstdint>

// World-space aggregate ecological sample returned by O(1) inspection queries.
struct EcologicalSample {
    bool valid = false;
    int cellCol = 0;
    int cellRow = 0;
    float elevationMeters = 0.0f;
    float temperatureC = 0.0f;
    float precipitationMmPerYear = 0.0f;
    float moisture = 0.0f;
    float soilFertility = 0.0f;
    float solarExposure = 0.0f;
    float windExposure = 0.0f;
    float snowCoverage = 0.0f;
    float floodSusceptibility = 0.0f;
    float soilDisturbance = 0.0f;
    float soilOrganicCarbonKg = 0.0f;
    float pollinationService = 0.0f;
    float wetland = 0.0f;
    float waterProximity = 0.0f;

    float totalBiomassKg = 0.0f;
    float totalCarbonKg = 0.0f;
    float grassBiomassKg = 0.0f;
    float groundCoverBiomassKg = 0.0f;
    float shrubBiomassKg = 0.0f;
    float canopyBiomassKg = 0.0f;
    float canopyCoverage = 0.0f;
    float canopyHeightMeters = 0.0f;
    float meanAgeYears = 0.0f;
    float understoryLight = 1.0f;
    float meanHealth = 0.0f;
    float meanStress = 0.0f;
    float deadwoodKg = 0.0f;
    float litterKg = 0.0f;
    float soilNutrient = 0.0f;
    float seedBank = 0.0f;
    float regenerationDensity = 0.0f;
    float mortalityRate = 0.0f;
    float speciesRichness = 0.0f;
    float biodiversity = 0.0f;
    float structuralComplexity = 0.0f;
    float successionProgress = 0.0f;
    std::uint8_t successionStage = 0u;
    std::uint8_t dominantSpecies = 0u;
    std::uint8_t representation = 0u;
    std::uint32_t organismCount = 0u;
    std::uint32_t cohortCount = 0u;
    std::uint32_t deadOrganismCount = 0u;
    std::uint32_t cohortPopulation = 0u;
    std::array<float, 8> speciesAbundance{};
    std::array<float, 7> structuralCoverage{};
};
