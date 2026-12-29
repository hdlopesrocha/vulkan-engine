#pragma once

#include <cstddef>
#include <cstdint>

#include <glm/glm.hpp>

// Compact history record for applied disturbance events.
struct EcologicalDisturbanceRecord {
    std::uint32_t id = 0u;
    std::uint8_t type = 0u;
    float timeYears = 0.0f;
    glm::vec2 center{0.0f};
    float radiusMeters = 0.0f;
    float intensity = 0.0f;
    std::size_t affectedOrganisms = 0u;
    std::size_t affectedCohorts = 0u;
    float killedBiomassKg = 0.0f;
};
