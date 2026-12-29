#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// Persistent social group (herd, flock, pack or colony). Groups keep stable
// ids and leader/membership semantics in detailed regions and are serialized.
struct WildlifeGroup {
    std::uint64_t id = 0u;
    std::uint32_t speciesIndex = 0u;
    std::uint32_t regionIndex = 0u;
    glm::vec2 center{0.0f};
    glm::vec2 velocity{0.0f};
    glm::vec2 homeCenter{0.0f};
    float homeRadiusMeters = 120.0f;
    std::uint64_t leaderId = 0u;
    std::uint32_t memberCount = 0u;
    float alarmLevel = 0.0f;
    float cohesion = 0.6f;
    std::uint8_t activity = 0u;
    bool active = true;
};
