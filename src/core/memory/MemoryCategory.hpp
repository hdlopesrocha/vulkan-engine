#pragma once

#include <cstddef>
#include <cstdint>

// Ownership category of memory tracked by the engine memory budget controller.
// The four categories are kept separate because they have different lifetime
// and eviction rules:
//   AuthoritativeWorld     persistent world state (octree nodes, payloads,
//                          saved terrain/brush edits); never evicted for a
//                          budget.
//   ReconstructibleDerived regenerable caches/derived data; may be evicted
//                          only through a registered reclaim provider.
//   Transient              short-lived generation/scratch/upload CPU data;
//                          explicit lifetime, never indefinitely retained.
//   GpuResident            Vulkan buffers/images/samplers/staging/deferred
//                          destruction; tracked independently from CPU bytes.
enum class MemoryCategory : std::uint8_t {
    AuthoritativeWorld = 0,
    ReconstructibleDerived,
    Transient,
    GpuResident,
    Count
};

inline constexpr std::size_t kMemoryCategoryCount =
    static_cast<std::size_t>(MemoryCategory::Count);

const char* memoryCategoryName(MemoryCategory category);
const char* memoryCategoryKey(MemoryCategory category);
bool memoryCategoryIsCpu(MemoryCategory category);
