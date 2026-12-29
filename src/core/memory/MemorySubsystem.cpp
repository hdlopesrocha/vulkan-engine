#include "src/core/memory/MemorySubsystem.hpp"

#include <cstring>

const char* memorySubsystemName(MemorySubsystem subsystem) {
    switch (subsystem) {
        case MemorySubsystem::Octree: return "Octree";
        case MemorySubsystem::SdfPayload: return "SDF payload";
        case MemorySubsystem::SdfCache: return "SDF cache";
        case MemorySubsystem::Terrain: return "Terrain";
        case MemorySubsystem::Vegetation: return "Vegetation";
        case MemorySubsystem::WorldGeneration: return "World generation";
        case MemorySubsystem::Streaming: return "Streaming";
        case MemorySubsystem::Rendering: return "Rendering";
        case MemorySubsystem::Assets: return "Assets";
        case MemorySubsystem::Ecology: return "Ecology";
        case MemorySubsystem::Geology: return "Geology";
        case MemorySubsystem::Ui: return "UI";
        case MemorySubsystem::Other: return "Other";
        default: return "Unknown";
    }
}

const char* memorySubsystemKey(MemorySubsystem subsystem) {
    switch (subsystem) {
        case MemorySubsystem::Octree: return "octree";
        case MemorySubsystem::SdfPayload: return "sdf_payload";
        case MemorySubsystem::SdfCache: return "sdf_cache";
        case MemorySubsystem::Terrain: return "terrain";
        case MemorySubsystem::Vegetation: return "vegetation";
        case MemorySubsystem::WorldGeneration: return "world_generation";
        case MemorySubsystem::Streaming: return "streaming";
        case MemorySubsystem::Rendering: return "rendering";
        case MemorySubsystem::Assets: return "assets";
        case MemorySubsystem::Ecology: return "ecology";
        case MemorySubsystem::Geology: return "geology";
        case MemorySubsystem::Ui: return "ui";
        case MemorySubsystem::Other: return "other";
        default: return "unknown";
    }
}

MemorySubsystem memorySubsystemFromKey(const char* key) {
    if (!key) return MemorySubsystem::Other;
    for (std::size_t i = 0; i < kMemorySubsystemCount; ++i) {
        const auto candidate = static_cast<MemorySubsystem>(i);
        if (std::strcmp(key, memorySubsystemKey(candidate)) == 0)
            return candidate;
    }
    return MemorySubsystem::Other;
}
