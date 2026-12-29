#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// Compact deterministic placement of one procedural leaf on a foliage cluster.
// Identities are stable across LOD/streaming/season updates because the id is
// derived from cluster + per-cluster leaf index.
struct BotanicalLeafPlacement {
    std::uint32_t id = 0u;
    std::uint32_t clusterIndex = 0u;
    glm::vec3 position{0.0f};
    glm::vec3 axisX{1.0f, 0.0f, 0.0f}; // along leaf length/petiole
    glm::vec3 axisY{0.0f, 1.0f, 0.0f}; // across leaf width
    glm::vec3 axisZ{0.0f, 0.0f, 1.0f}; // leaf normal
    float scale = 1.0f;
    float phase = 0.0f;
    float droop = 0.0f;
    float sunExposure = 0.5f;
};
