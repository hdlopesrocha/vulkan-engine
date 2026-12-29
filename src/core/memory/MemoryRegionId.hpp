#pragma once

#include <cstdint>

// Stable region identifier for per-region accounting and residency tracking.
// 0 is the global/unassigned region and is not stored in the region map.
using MemoryRegionId = std::uint64_t;

inline constexpr MemoryRegionId kMemoryRegionGlobal = 0;

// Stable FNV-1a hash of a caller-supplied region key (grid cell name, chunk
// key, ...). The same key always maps to the same region id across runs.
MemoryRegionId memoryRegionIdFromKey(const char* key);
