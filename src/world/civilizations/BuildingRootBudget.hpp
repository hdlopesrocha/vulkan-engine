#pragma once

#include <cstdint>
#include <string>

class MemoryBudgetController;

// Configurable preflight budget for one octree root group. The default root
// length cap is deliberately finite so an accidental city-wide aggregate root
// is rejected before any allocation. Node/byte caps compare the conservative
// worst-case octree upper bound derived from the root size and smallest
// document tile; when explicit caps are zero and a MemoryBudgetController is
// supplied, its existing Octree admission headroom is reused (no second
// accounting system).
struct BuildingRootBudget {
    float maxRootLengthMeters = 512.0f;  // 0 disables the length cap
    std::uint64_t maxEstimatedNodes = 0;  // 0 = controller headroom or unlimited
    std::uint64_t maxEstimatedBytes = 0;  // 0 = controller headroom or unlimited
    MemoryBudgetController* memoryBudgetController = nullptr;  // non-owning

    bool validate(std::string* error = nullptr) const;
};
