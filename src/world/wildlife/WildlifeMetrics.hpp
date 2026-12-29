#pragma once

#include <cstdint>
#include <vector>

// Population/community metrics cached by state revision.
struct WildlifeMetrics {
    bool valid = false;
    std::uint64_t stateRevision = 0u;
    double timeYears = 0.0;
    std::size_t totalPopulation = 0u;
    std::size_t individualCount = 0u;
    std::size_t cohortCount = 0u;
    std::size_t groupCount = 0u;
    std::size_t carcassCount = 0u;
    std::vector<std::uint32_t> speciesCounts;
    std::vector<float> speciesBiomassKg;
    float totalBiomassKg = 0.0f;
    float speciesRichness = 0.0f;
    float shannonDiversity = 0.0f;
    float meanHealth = 0.0f;
    float meanEnergy = 0.0f;
    float meanHunger = 0.0f;
    float meanHydration = 0.0f;
    float meanStress = 0.0f;
    float predatorPreyRatio = 0.0f;
    float carryingPressure = 0.0f;
    std::size_t births = 0u;
    std::size_t deaths = 0u;
    std::size_t predationDeaths = 0u;
    std::size_t starvationDeaths = 0u;
    std::size_t dehydrationDeaths = 0u;
    std::size_t diseaseDeaths = 0u;
    std::size_t ageDeaths = 0u;
    std::size_t migrationsStarted = 0u;
    std::size_t matings = 0u;
    std::size_t detailedRegions = 0u;
    std::size_t cohortRegions = 0u;
    std::size_t statisticalRegions = 0u;
};
