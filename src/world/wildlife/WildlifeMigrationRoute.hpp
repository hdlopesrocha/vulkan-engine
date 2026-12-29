#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

// Persistent waypoint route for seasonal/resource/climate migration. Animals
// move continuously along waypoints through terrain-aware movement; no
// teleporting occurs and route state survives region boundaries.
struct WildlifeMigrationRoute {
    std::uint64_t id = 0u;
    std::uint32_t speciesIndex = 0u;
    std::vector<glm::vec2> waypoints;
    std::uint32_t createdStep = 0u;
    float reasonStress = 0.0f;
    bool seasonal = false;
};
