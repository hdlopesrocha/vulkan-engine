#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/insects/InvertebrateActivityPattern.hpp"
#include "src/world/insects/InvertebrateCategory.hpp"
#include "src/world/insects/InvertebrateRepresentation.hpp"

// Data-driven immutable species definition for Phase 16 insect, pollinator,
// decomposer, soil-organism and fungal ecology. The simulation core never
// hard-codes a particular species; all traits are sanitized and extensible.
struct InvertebrateSpeciesProfile {
    std::string id;
    std::string commonName;
    std::string scientificName;
    InvertebrateCategory category = InvertebrateCategory::PollinatingInsect;
    InvertebrateRepresentation representation =
        InvertebrateRepresentation::Individual;
    InvertebrateActivityPattern activityPattern =
        InvertebrateActivityPattern::Diurnal;

    // Host / interaction relationships resolved by id at world initialization.
    std::vector<std::string> hostPlantSpeciesIds;
    std::vector<std::string> preySpeciesIds;
    std::vector<std::string> consumedByWildlifeSpeciesIds;

    // Body and visual traits.
    float bodyLengthMeters = 0.02f;
    float bodyHeightMeters = 0.01f;
    float bodyMassKg = 0.0001f;
    float wingSpanMeters = 0.0f;
    float visualScale = 1.0f;
    bool hasWings = false;
    bool swarming = false;
    std::uint8_t bodyMaterialStyle = 0u;
    std::uint8_t secondaryMaterialStyle = 4u;
    std::uint8_t accentMaterialStyle = 6u;
    glm::vec3 bodyColor{0.30f, 0.24f, 0.12f};
    glm::vec3 secondaryColor{0.55f, 0.45f, 0.25f};
    glm::vec3 accentColor{0.12f, 0.10f, 0.08f};

    // Activity and climate tolerances.
    float minActivityTemperatureC = 5.0f;
    float preferredMinTemperatureC = 15.0f;
    float preferredMaxTemperatureC = 28.0f;
    float maxActivityTemperatureC = 38.0f;
    float preferredMoistureMin = 0.15f;
    float preferredMoistureMax = 0.85f;
    float maxWindExposure = 0.75f;
    float maxPrecipitation = 0.65f;
    float droughtTolerance = 0.45f;
    float frostTolerance = 0.15f;
    float snowTolerance = 0.10f;
    float activitySeasonStart = 0.15f;
    float activitySeasonEnd = 0.85f;
    float overwinteringSurvival = 0.35f;
    float dailyActivitySpan = 0.60f;

    // Movement.
    float flightSpeedMps = 3.0f;
    float walkSpeedMps = 0.20f;
    float maxFlightAltitudeMeters = 3.0f;
    float forageRangeMeters = 90.0f;
    float dispersalDistanceMeters = 180.0f;
    float homeRangeRadiusMeters = 120.0f;

    // Feeding / pollination / soil process traits.
    float nectarPreference = 0.0f;
    float pollenPreference = 0.0f;
    float leafHerbivoryRate = 0.0f;
    float flowerHerbivoryRate = 0.0f;
    float fruitHerbivoryRate = 0.0f;
    float rootHerbivoryRate = 0.0f;
    float predationRate = 0.0f;
    float decompositionRate = 0.0f;
    float soilProcessingRate = 0.0f;
    float mycorrhizalGrowthRate = 0.0f;
    float nutrientExchangeRate = 0.0f;
    float pollinationEfficiency = 0.0f;
    float flowerConstancy = 0.5f;
    float feedingRateKgPerDay = 0.001f;

    // Population / life history.
    float baseDensityPerSquareKm = 100.0f;
    float maxPopulationPerCell = 500.0f;
    float growthRate = 0.8f;
    float mortalityRate = 0.15f;
    float generationYears = 0.25f;
    float maturityYears = 0.08f;
    float fecundity = 8.0f;
    float baseSoilBiomassKgPerCell = 0.0f;
    float microbeActivityRate = 0.0f;
    float fungalActivityRate = 0.0f;
    float earthwormActivityRate = 0.0f;
    float decompositionEfficiency = 0.0f;
    float mineralizationFraction = 0.06f;
    float organicCarbonFraction = 0.25f;
    float soilDisturbanceRate = 0.0f;
    float mycorrhizalCompatibility = 0.0f;
    float networkEdgeRadiusMeters = 48.0f;
    float networkGrowthRate = 0.0f;
    float networkDecayRate = 0.02f;

    // Colony traits (social bees/ants).
    float colonyFoundingWorkers = 40.0f;
    float colonyMaxWorkers = 800.0f;
    float colonyForageRate = 0.12f;
    float colonyFoodCapacity = 40.0f;
    float colonyBroodRate = 0.08f;
    float colonyMortalityRate = 0.05f;
    float colonyForagingRadiusMeters = 180.0f;
    float colonySwarmThreshold = 0.75f;

    bool isPollinator() const {
        return pollinationEfficiency > 0.0f;
    }
    bool isHerbivore() const {
        return leafHerbivoryRate > 0.0f || flowerHerbivoryRate > 0.0f ||
               fruitHerbivoryRate > 0.0f || rootHerbivoryRate > 0.0f;
    }
    bool isPredator() const { return predationRate > 0.0f; }
    bool isDecomposer() const {
        return decompositionRate > 0.0f || soilProcessingRate > 0.0f;
    }
    bool isSocial() const {
        return representation == InvertebrateRepresentation::Colony;
    }

    void sanitize();
};
