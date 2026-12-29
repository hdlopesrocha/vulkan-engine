#pragma once

#include <cstdint>

// Undirected local spatial connectivity edge between two mycorrhizal network
// nodes; strength/age grow with compatible activity and decay under stress.
struct MycorrhizalNetworkEdge {
    std::uint64_t nodeA = 0u;
    std::uint64_t nodeB = 0u;
    float strength = 0.0f;
    float ageYears = 0.0f;
    bool active = true;
};
