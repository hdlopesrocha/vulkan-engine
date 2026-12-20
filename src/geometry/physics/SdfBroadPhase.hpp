#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

// Deterministic uniform-grid broad phase for SDF rigid bodies. Dynamic and
// static bounds share the grid; pair generation returns unique sorted pairs
// (dynamic-dynamic and dynamic-static) and never tests static-static pairs.
class SdfBroadPhase {
public:
    SdfBroadPhase();

    void configure(float cellSize);
    float cellSize() const { return cellSize_; }
    void clear();

    void insert(uint32_t bodyId, const glm::vec3& worldMin,
                const glm::vec3& worldMax, bool isStatic);
    void remove(uint32_t bodyId);
    void update(uint32_t bodyId, const glm::vec3& worldMin,
                const glm::vec3& worldMax, bool isStatic);

    void query(const glm::vec3& worldMin, const glm::vec3& worldMax,
               std::vector<uint32_t>& outIds) const;
    void computePairs(std::vector<std::pair<uint32_t, uint32_t>>& outPairs) const;

    size_t trackedBodies() const { return bounds_.size(); }
    size_t occupiedCells() const { return cells_.size(); }
    uint64_t candidatePairsLastBuild() const { return candidatePairs_; }
    void resetStats() { candidatePairs_ = 0; cellTests_ = 0; }

private:
    struct Bounds {
        glm::vec3 min = glm::vec3(0.0f);
        glm::vec3 max = glm::vec3(0.0f);
        bool isStatic = false;
        std::vector<std::array<int, 3>> cells;
    };
    using CellKey = std::array<int, 3>;

    std::vector<CellKey> cellsFor(const glm::vec3& mn, const glm::vec3& mx) const;
    void unlinkCells(uint32_t bodyId);

    float invCellSize_ = 2.0f;
    float cellSize_ = 0.5f;
    std::map<uint32_t, Bounds> bounds_;
    std::map<CellKey, std::vector<uint32_t>> cells_;
    mutable uint64_t candidatePairs_ = 0;
    mutable uint64_t cellTests_ = 0;
};
