#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// O(1) world-space wildlife/habitat sample for inspection and CPU debug maps.
struct WildlifeSample {
    bool valid = false;
    int cellCol = 0;
    int cellRow = 0;
    float elevationMeters = 0.0f;
    float temperatureC = 0.0f;
    float moisture = 0.0f;
    float snowCoverage = 0.0f;
    float waterProximity = 0.0f;
    float floodSusceptibility = 0.0f;
    float grassCover = 0.0f;
    float shrubCover = 0.0f;
    float canopyCover = 0.0f;
    float foodAvailability = 0.0f;
    float waterAvailability = 0.0f;
    float shelterCover = 0.0f;
    float habitatSuitability = 0.0f;
    std::uint32_t animalCount = 0u;
    std::uint32_t cohortPopulation = 0u;
    std::uint32_t groupCount = 0u;
    std::uint32_t carcassCount = 0u;
    float speciesRichness = 0.0f;
    std::uint8_t dominantSpecies = 0u;
    std::uint8_t representation = 0u;
    float meanHealth = 0.0f;
    float meanEnergy = 0.0f;
    float meanHunger = 0.0f;
    float meanHydration = 0.0f;
    float meanStress = 0.0f;
    float predatorPressure = 0.0f;
    float preyAvailability = 0.0f;
};
