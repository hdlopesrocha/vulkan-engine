#pragma once

#include <array>
#include <cstdint>
#include <vector>

// Spatial-scale ecological metrics; cached by state revision and query region.
struct EcologicalMetrics {
    bool valid = false;
    std::uint64_t stateRevision = 0u;
    float scaleMeters = 0.0f;
    float areaSquareMeters = 0.0f;
    std::vector<uint32_t> speciesCounts;
    std::vector<float> speciesRelativeAbundance;
    float speciesRichness = 0.0f;
    float shannonDiversity = 0.0f;
    float evenness = 0.0f;
    float totalBiomassKg = 0.0f;
    float totalCarbonKg = 0.0f;
    float meanCanopyDensity = 0.0f;
    std::array<float, 4> ageDistribution{{0.0f, 0.0f, 0.0f, 0.0f}};
    std::array<float, 4> biomassAgeDistribution{{0.0f, 0.0f, 0.0f, 0.0f}};
    std::array<float, 7> biomassByLayer{{0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                         0.0f, 0.0f}};
    float biomassCanopyFraction = 0.0f;
    float biomassUnderstoryFraction = 0.0f;
    float deadwoodAbundanceKg = 0.0f;
    float litterAbundanceKg = 0.0f;
    float regenerationDensity = 0.0f;
    float mortalityRate = 0.0f;
    float regenerationToMortalityRatio = 0.0f;
    float habitatDiversity = 0.0f;
    float structuralComplexity = 0.0f;
    float stabilityIndicator = 0.0f;
    std::size_t organismCount = 0u;
    std::size_t cohortCount = 0u;
    std::size_t regionCellCount = 0u;
};
