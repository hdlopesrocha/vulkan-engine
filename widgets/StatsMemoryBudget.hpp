#pragma once

#include <cstdint>

namespace app {

// One GPU memory-budget row drawn by the stats overlay (VK_EXT_memory_budget).
struct StatsMemoryBudget {
    uint64_t flags = 0;
    uint64_t usage = 0;
    uint64_t budget = 0;
    uint64_t size = 0;
};

} // namespace app
