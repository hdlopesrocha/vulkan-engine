#pragma once

#include <cstdint>
#include <string>

#include "src/geometry/octree/residency/ChunkError.hpp"
#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/residency/ChunkPageOutRefusalReason.hpp"

// CPU-side lifecycle notification for future renderer/GPU coordination (Phase
// 5). No renderer/Vulkan type is referenced here.
struct ChunkLifecycleEvent {
    enum class Kind : std::uint8_t {
        Registered = 0,
        Dirty,
        SaveRequested,
        Saved,
        SaveFailed,
        PageOutRequested,
        PageOutCompleted,
        PageOutAborted,
        PageInRequested,
        PageInCompleted,
        PageInFailed,
        Unregistered
    };

    Kind kind = Kind::Registered;
    ChunkKey key;
    std::uint64_t revision = 0;
    std::uint64_t persistedRevision = 0;
    std::uint64_t generation = 0;
    ChunkError error;
    ChunkPageOutRefusalReason refusalReason =
        ChunkPageOutRefusalReason::None;
    std::string message;
};

inline constexpr const char* chunkLifecycleEventKindName(
    ChunkLifecycleEvent::Kind kind) {
    switch (kind) {
        case ChunkLifecycleEvent::Kind::Registered: return "Registered";
        case ChunkLifecycleEvent::Kind::Dirty: return "Dirty";
        case ChunkLifecycleEvent::Kind::SaveRequested: return "SaveRequested";
        case ChunkLifecycleEvent::Kind::Saved: return "Saved";
        case ChunkLifecycleEvent::Kind::SaveFailed: return "SaveFailed";
        case ChunkLifecycleEvent::Kind::PageOutRequested:
            return "PageOutRequested";
        case ChunkLifecycleEvent::Kind::PageOutCompleted:
            return "PageOutCompleted";
        case ChunkLifecycleEvent::Kind::PageOutAborted:
            return "PageOutAborted";
        case ChunkLifecycleEvent::Kind::PageInRequested:
            return "PageInRequested";
        case ChunkLifecycleEvent::Kind::PageInCompleted:
            return "PageInCompleted";
        case ChunkLifecycleEvent::Kind::PageInFailed: return "PageInFailed";
        case ChunkLifecycleEvent::Kind::Unregistered: return "Unregistered";
    }
    return "Unknown";
}
