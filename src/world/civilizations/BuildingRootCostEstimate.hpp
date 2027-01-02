#pragma once

#include <cstdint>

// Preflight cost diagnostics for one root group. The node/byte figures are
// conservative upper bounds for a full octree down to the smallest document
// tile across all placed models, not measured adaptive node counts: actual
// adaptive octree counts are measured after stamping (Octree::memoryStats()).
// `memoryBudgetHeadroomBytes`/`memoryBudgetNodeAllowance` reuse the existing
// MemoryBudgetController admission headroom when the caller supplies one.
struct BuildingRootCostEstimate {
    double rootLength = 0.0;
    float minTile = 0.0f;
    std::uint32_t maxDepth = 0;
    std::uint64_t leafGridSide = 0;
    std::uint64_t leafGridCells = 0;
    std::uint64_t worstCaseNodesUpperBound = 0;
    std::uint64_t estimatedBytesUpperBound = 0;
    std::uint64_t bytesPerNode = 0;
    std::uint64_t memoryBudgetHeadroomBytes = 0;
    bool hasMemoryBudgetHeadroom = false;
    std::uint64_t memoryBudgetNodeAllowance = 0;
    std::uint32_t totalOperations = 0;
    std::uint32_t modelCount = 0;
};
