#pragma once

#include <cstdint>

// One GPU memory-budget row drawn by the Stats widget (VK_EXT_memory_budget).
struct StatsMemoryBudget {
    uint64_t flags = 0;
    uint64_t usage = 0;
    uint64_t budget = 0;
    uint64_t size = 0;
};

