#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/world/ecosystem/EcosystemDisturbanceType.hpp"

// Common deterministic disturbance event interface for fire, windthrow,
// drought, flooding/water stress and generic mortality. No wildfire spread or
// atmospheric storm simulation is implemented; events affect ecological state
// coherently and allow subsequent recovery.
struct EcologicalDisturbanceEvent {
    std::uint32_t id = 0u;
    EcosystemDisturbanceType type = EcosystemDisturbanceType::Windthrow;
    glm::vec2 center{0.0f};
    float radiusMeters = 512.0f;
    float intensity = 0.5f;
    float startTimeYears = 0.0;
    float durationYears = 0.0f;
    std::uint32_t seed = 0u;
    bool applied = false;
};
