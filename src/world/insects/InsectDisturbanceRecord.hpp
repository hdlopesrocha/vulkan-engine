#pragma once

#include <cstddef>
#include <cstdint>

#include <glm/glm.hpp>

struct InsectDisturbanceRecord {
    std::uint32_t id = 0u;
    std::uint8_t type = 0u;
    float timeYears = 0.0f;
    glm::vec2 center{0.0f};
    float radiusMeters = 0.0f;
    float intensity = 0.0f;
    std::size_t affected = 0u;
    float mortalityBiomassKg = 0.0f;
};
