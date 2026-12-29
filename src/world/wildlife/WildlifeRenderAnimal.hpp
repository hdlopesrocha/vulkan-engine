#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// Compact renderer-facing animal/aggregate representation derived from
// persistent simulation state. Renderers never mutate simulation state.
struct WildlifeRenderAnimal {
    std::uint64_t id = 0u;
    std::uint32_t speciesIndex = 0u;
    glm::vec2 position{0.0f};
    float elevationMeters = 0.0f;
    glm::vec3 groundNormal{0.0f, 1.0f, 0.0f};
    glm::vec2 heading{1.0f, 0.0f};
    float speedMps = 0.0f;
    float altitudeMeters = 0.0f;
    float locomotionPhase = 0.0f;
    std::uint8_t behavior = 0u;
    std::uint8_t activity = 0u;
    std::uint8_t developmentalStage = 0u;
    float ageYears = 0.0f;
    float health = 1.0f;
    float energy = 0.7f;
    float scale = 1.0f;
    std::uint32_t aggregateCount = 1u;
    bool aggregate = false;
};
