#pragma once

#include <cstdint>
#include <vector>

struct InsectMetrics {
    bool valid = false;
    std::uint64_t stateRevision = 0u;
    double timeYears = 0.0;
    std::size_t individualCount = 0u;
    std::size_t colonyCount = 0u;
    std::size_t populationCount = 0u;
    std::size_t totalInsects = 0u;
    float insectBiomassKg = 0.0f;
    float pollinatorBiomassKg = 0.0f;
    float herbivoreBiomassKg = 0.0f;
    float predatorBiomassKg = 0.0f;
    float decomposerBiomassKg = 0.0f;
    float colonyWorkers = 0.0f;
    float colonyFoodReserves = 0.0f;
    float meanColonyHealth = 0.0f;
    float pollinatorPopulation = 0.0f;
    float pollinatorActivity = 0.0f;
    float flowerVisits = 0.0f;
    float flowerVisitationRate = 0.0f;
    float pollinationService = 0.0f;
    float pollinationSuccess = 0.0f;
    float flowerAvailability = 0.0f;
    float plantReproductiveSuccess = 0.0f;
    float herbivoryPressure = 0.0f;
    float leafConsumedKg = 0.0f;
    float flowerConsumedKg = 0.0f;
    float microbialBiomassKg = 0.0f;
    float fungalBiomassKg = 0.0f;
    float earthwormBiomassKg = 0.0f;
    float mycorrhizalBiomassKg = 0.0f;
    float soilOrganismActivity = 0.0f;
    float decompositionKg = 0.0f;
    float decompositionRate = 0.0f;
    float nutrientMineralizationKg = 0.0f;
    float organicCarbonAccumulationKg = 0.0f;
    float organicMatterTurnover = 0.0f;
    float mycorrhizalNodes = 0.0f;
    float mycorrhizalEdges = 0.0f;
    float mycorrhizalConnectivity = 0.0f;
    float insectRichness = 0.0f;
    float insectDiversity = 0.0f;
    float colonyDensity = 0.0f;
    float foodWebLinks = 0.0f;
    float foodWebConnectivity = 0.0f;
    float wildlifeConsumedBiomassKg = 0.0f;
    float predationBiomassKg = 0.0f;
    std::size_t births = 0u;
    std::size_t deaths = 0u;
    std::size_t flowerVisitsCount = 0u;
    std::size_t colonySwarms = 0u;
    std::size_t detailedRegions = 0u;
    std::size_t aggregateRegions = 0u;
    std::vector<std::uint32_t> speciesCounts;
    std::vector<float> speciesBiomassKg;
};
