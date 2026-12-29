#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// Compact renderer-facing insect/colony/swarm record. Stable IDs are stable
// simulation IDs; renderer never owns authoritative state.
struct InsectRenderItem {
    std::uint64_t id = 0u;
    std::uint32_t speciesIndex = 0u;
    glm::vec2 position{0.0f};
    glm::vec2 previousPosition{0.0f};
    float elevationMeters = 0.0f;
    float altitudeMeters = 0.0f;
    glm::vec3 groundNormal{0.0f, 1.0f, 0.0f};
    glm::vec2 heading{1.0f, 0.0f};
    float speedMps = 0.0f;
    float wingPhase = 0.0f;
    std::uint8_t behavior = 0u;
    std::uint8_t kind = 0u; // 0 individual, 1 colony entrance, 2 swarm/aggregate
    float scale = 1.0f;
    float bodyLengthMeters = 0.02f;
    float bodyHeightMeters = 0.01f;
    float wingSpanMeters = 0.0f;
    bool hasWings = false;
    bool swarming = false;
    bool hasTrail = false;
    std::uint32_t aggregateCount = 1u;
};
