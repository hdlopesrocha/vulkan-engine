#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/mapping/SurfaceMappingGpuLayout.hpp"

namespace surface_mapping::detail {

// Stable key for one integer lattice cell (the lattice spacing is the mapping
// chart/seed placement spacing). Coordinates are clamped to +-2^20 so packing
// into 64 bits is lossless for every practical world extent.
inline uint64_t cellKey(const glm::ivec3& c) {
    constexpr int64_t kBias = 1 << 20;
    const uint64_t x = static_cast<uint64_t>(int64_t(c.x) + kBias) & ((1u << 21u) - 1u);
    const uint64_t y = static_cast<uint64_t>(int64_t(c.y) + kBias) & ((1u << 21u) - 1u);
    const uint64_t z = static_cast<uint64_t>(int64_t(c.z) + kBias) & ((1u << 21u) - 1u);
    return x | (y << 21u) | (z << 42u);
}

struct SeedNeighbor {
    uint64_t key = 0;
    float distance = 0.0f;
};

struct SeedRecord {
    glm::ivec3 cell{0};
    glm::vec3 pos{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec3 e1Ref{1.0f, 0.0f, 0.0f};
    glm::vec3 e2Ref{0.0f, 0.0f, 1.0f};
    glm::vec3 e1{1.0f, 0.0f, 0.0f};
    glm::vec2 offset{0.0f};
    float maxWalk = 36.0f;
    float phi = 0.0f;
    bool valid = true;
    std::vector<SeedNeighbor> neighbors;
};

// One undirected adjacency relation, stored in both local tangent frames:
//   - frame: phiB = phiA + deltaAB
//   - offset: offsetA - offsetB = Rot(-phiB) * logAInBRef
struct SeedEdge {
    uint64_t keyA = 0;
    uint64_t keyB = 0;
    float distAB = 0.0f;
    float distBA = 0.0f;
    float deltaAB = 0.0f;
    float deltaBA = 0.0f;
    glm::vec2 logAInBRef{0.0f}; // Log_{seed B}(seed A), in B's reference frame
    glm::vec2 logBInARef{0.0f}; // Log_{seed A}(seed B), in A's reference frame
    float weight = 1.0f;
};

struct ChartRecord {
    glm::ivec3 cell{0};
    glm::vec3 origin{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec3 e1{1.0f, 0.0f, 0.0f};
    glm::vec3 e2{0.0f, 0.0f, 1.0f};
    float maxRadius = 32.0f;
    float validityRadius = 0.0f;
    float radialStep = 4.0f;
    int radialCount = 12;
    int radialSegments = 0;
    float uvCos = 1.0f;
    float uvSin = 0.0f;
    glm::vec2 uvOffset{0.0f};
    bool valid = false;
    // radialSegments * radialCount * kChartCellWords vec4 spline records.
    std::vector<glm::vec4> data;
};

struct SeedCacheData {
    uint64_t revision = 0;
    std::map<uint64_t, SeedRecord> records;
    std::vector<SeedEdge> edges;
    std::vector<glm::ivec3> latticeCells;
    uint64_t acceptedCandidates = 0;
    uint64_t rejectedCandidates = 0;
};

struct ChartCacheData {
    uint64_t revision = 0;
    std::map<uint64_t, ChartRecord> records;
    std::vector<glm::ivec3> latticeCells;
    uint64_t acceptedCandidates = 0;
    uint64_t rejectedCandidates = 0;
};

}  // namespace surface_mapping::detail
