#pragma once

#include <cstdint>

#include <glm/glm.hpp>

struct InsectSample {
    bool valid = false;
    int cellCol = 0;
    int cellRow = 0;
    float elevationMeters = 0.0f;
    float temperatureC = 0.0f;
    float moisture = 0.0f;
    float season = 0.0f;
    float flowerAvailability = 0.0f;
    float nectarAvailability = 0.0f;
    float pollenAvailability = 0.0f;
    std::uint32_t floweringPlantSpecies = 0u;
    std::uint32_t insectIndividuals = 0u;
    std::uint32_t insectPopulations = 0u;
    std::uint32_t colonies = 0u;
    float insectBiomassKg = 0.0f;
    float pollinatorBiomassKg = 0.0f;
    float pollinatorActivity = 0.0f;
    float flowerVisitation = 0.0f;
    float pollinationService = 0.0f;
    float pollinationSuccess = 0.0f;
    float herbivoryPressure = 0.0f;
    float leafConsumedKg = 0.0f;
    float flowerConsumedKg = 0.0f;
    float colonyWorkers = 0.0f;
    float colonyFoodReserves = 0.0f;
    float microbialBiomassKg = 0.0f;
    float fungalBiomassKg = 0.0f;
    float earthwormBiomassKg = 0.0f;
    float mycorrhizalBiomassKg = 0.0f;
    float soilOrganismActivity = 0.0f;
    float decompositionRate = 0.0f;
    float organicMatterTurnover = 0.0f;
    float organicCarbonKg = 0.0f;
    float mycorrhizalConnectivity = 0.0f;
    float insectRichness = 0.0f;
    float foodWebConnectivity = 0.0f;
    float plantReproductiveSuccess = 0.0f;
    std::uint8_t representation = 0u;
};
