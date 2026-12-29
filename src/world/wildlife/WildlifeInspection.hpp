#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// Detailed readout for a selected/nearest animal.
struct WildlifeInspection {
    bool valid = false;
    std::uint64_t animalId = 0u;
    std::uint32_t speciesIndex = 0u;
    std::uint32_t regionIndex = 0u;
    glm::vec2 position{0.0f};
    float elevationMeters = 0.0f;
    float ageYears = 0.0f;
    std::uint8_t developmentalStage = 0u;
    std::uint8_t sex = 0u;
    float bodyMassKg = 0.0f;
    float health = 0.0f;
    float energy = 0.0f;
    float hunger = 0.0f;
    float hydration = 0.0f;
    float stress = 0.0f;
    float fear = 0.0f;
    std::uint8_t behavior = 0u;
    std::uint8_t activity = 0u;
    std::uint64_t groupId = 0u;
    std::uint32_t groupSize = 0u;
    std::uint64_t motherId = 0u;
    glm::vec2 homeCenter{0.0f};
    float homeRadiusMeters = 0.0f;
    bool migrating = false;
    std::uint64_t routeId = 0u;
    float temperatureC = 0.0f;
    float moisture = 0.0f;
    float waterProximity = 0.0f;
    float foodAvailability = 0.0f;
    float habitatSuitability = 0.0f;
};
