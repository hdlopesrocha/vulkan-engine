#pragma once

#include <cstddef>
#include <cstdint>

// Logical memory-owning subsystem. Fixed enum so accounting hot paths use
// atomic slots instead of string maps. Budget limits and diagnostics are still
// keyed by the stable names/keys below.
enum class MemorySubsystem : std::uint8_t {
    Octree = 0,
    SdfPayload,
    SdfCache,
    Terrain,
    Vegetation,
    WorldGeneration,
    Streaming,
    Rendering,
    Assets,
    Ecology,
    Geology,
    Ui,
    Other,
    Count
};

inline constexpr std::size_t kMemorySubsystemCount =
    static_cast<std::size_t>(MemorySubsystem::Count);

const char* memorySubsystemName(MemorySubsystem subsystem);
const char* memorySubsystemKey(MemorySubsystem subsystem);
MemorySubsystem memorySubsystemFromKey(const char* key);
