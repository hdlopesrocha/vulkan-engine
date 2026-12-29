#pragma once

#include <cstdint>

#include <glm/glm.hpp>

struct InsectInspection {
    bool valid = false;
    std::uint8_t entityKind = 0u; // 0 individual, 1 colony, 2 population, 3 soil/network
    std::uint64_t entityId = 0u;
    std::uint32_t speciesIndex = 0u;
    std::uint32_t regionIndex = 0u;
    glm::vec2 position{0.0f};
    float elevationMeters = 0.0f;
    float ageYears = 0.0f;
    float health = 0.0f;
    float energy = 0.0f;
    float hydration = 0.0f;
    float stress = 0.0f;
    std::uint8_t behavior = 0u;
    std::uint64_t colonyId = 0u;
    float workers = 0.0f;
    float brood = 0.0f;
    float foodReserves = 0.0f;
    float count = 0.0f;
    float biomassKg = 0.0f;
    float flowerVisits = 0.0f;
    float pollinationDeposited = 0.0f;
    float feedingPressureKg = 0.0f;
    float flowerAvailability = 0.0f;
    float pollinationService = 0.0f;
    float microbialActivity = 0.0f;
    float fungalActivity = 0.0f;
    float earthwormActivity = 0.0f;
    float decompositionRate = 0.0f;
    float organicCarbonKg = 0.0f;
    float mycorrhizalColonization = 0.0f;
    float mycorrhizalConnectivity = 0.0f;
    float temperatureC = 0.0f;
    float moisture = 0.0f;
    float habitatSuitability = 0.0f;
    bool isPollinator = false;
    bool isHerbivore = false;
    bool isPredator = false;
    bool isDecomposer = false;
};
