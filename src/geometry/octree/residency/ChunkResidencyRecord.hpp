#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include <glm/glm.hpp>

#include "src/geometry/octree/residency/ChunkDurabilityState.hpp"
#include "src/geometry/octree/residency/ChunkError.hpp"
#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/residency/ChunkPageOutPhase.hpp"
#include "src/geometry/octree/residency/ChunkPageOutRefusalReason.hpp"
#include "src/geometry/octree/residency/ChunkPayloadKind.hpp"
#include "src/geometry/octree/residency/ChunkPriority.hpp"
#include "src/geometry/octree/residency/ChunkRepresentationKind.hpp"
#include "src/geometry/octree/residency/ChunkResidencyState.hpp"

class Octree;

// Copyable diagnostic snapshot of one chunk's orthogonal residency,
// durability, revision, access-protection and representation dimensions.
struct ChunkResidencyRecord {
    ChunkKey key;
    std::shared_ptr<Octree> tree;
    glm::vec3 cubeMin{0.0f};
    float cubeLength = 0.0f;

    ChunkResidencyState residency = ChunkResidencyState::PagedOut;
    ChunkDurabilityState durability = ChunkDurabilityState::NeverPersisted;
    ChunkRepresentationKind representation = ChunkRepresentationKind::Unknown;
    bool persistedLosslessExact = false;

    std::uint64_t currentRevision = 0;
    std::uint64_t persistedRevision = 0;
    bool dirty = false;
    bool hasPersistedFile = false;
    ChunkPayloadKind persistedKind = ChunkPayloadKind::OctreeGzip;
    std::uint32_t persistedPayloadVersion = 0;
    std::uint64_t fileBytes = 0;
    std::uint32_t fileCrc32 = 0;

    std::uint32_t pinCount = 0;
    std::uint32_t activeUsers = 0;
    std::uint32_t readerCount = 0;
    std::uint32_t pendingLoadWaiters = 0;
    std::uint64_t pendingLoadTicket = 0;
    std::uint64_t pagerLoadTicket = 0;

    bool saveRequested = false;
    bool saveInFlight = false;
    bool loadInFlight = false;
    bool pendingDetach = false;
    bool pendingAttach = false;
    // Phase 5 pending page-out diagnostics (copyable values only; no renderer
    // or OctreeNode pointers).
    std::uint64_t pendingPageOutRequestId = 0;
    ChunkPageOutPhase pendingPageOutPhase = ChunkPageOutPhase::None;
    std::uint64_t pendingGateTicket = 0;
    std::uint64_t pendingPageOutAgeTicks = 0;
    std::string pendingGateReason;
    bool deferredLoad = false;
    ChunkPriority deferredLoadPriority = ChunkPriority::Normal;

    std::uint64_t generation = 0;
    std::uint64_t lastUseTick = 0;
    float cameraDistance = 0.0f;
    float priority = 0.0f;
    float regenerationCost = 1.0f;

    std::uint64_t nodeCount = 0;
    std::uint64_t childBlockCount = 0;
    std::uint64_t logicalResidentBytes = 0;
    std::uint64_t lastLogicalBytesRemoved = 0;
    std::uint64_t lastAllocatorBytesReleased = 0;
    std::uint64_t lastPayloadBytesReleased = 0;

    ChunkError lastSaveError;
    ChunkError lastLoadError;
    ChunkPageOutRefusalReason lastPageOutRefusal =
        ChunkPageOutRefusalReason::None;
    std::string lastMessage;
};
