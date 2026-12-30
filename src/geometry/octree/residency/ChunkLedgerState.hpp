#pragma once

#include <cstdint>

#include "src/geometry/octree/residency/ChunkError.hpp"
#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/residency/ChunkLoadState.hpp"
#include "src/geometry/octree/residency/ChunkPayloadKind.hpp"
#include "src/geometry/octree/residency/ChunkPriority.hpp"
#include "src/geometry/octree/residency/ChunkSaveState.hpp"

// Per-key persistence ledger record. Revisions are monotonic per registered
// key: currentRevision is bumped by markDirty(), persistedRevision advances
// only after a durable publish and never regresses. Saving/loading flags and
// generation numbers describe pager operations; Phase 4 live residency,
// access guards and page-out/page-in live in ChunkResidencyManager's separate
// per-chunk ledger.
struct ChunkLedgerState {
    ChunkKey key;
    bool sourceRegistered = false;
    std::uint64_t currentRevision = 0;
    std::uint64_t persistedRevision = 0;
    ChunkSaveState saveState = ChunkSaveState::Clean;
    ChunkLoadState loadState = ChunkLoadState::Idle;
    bool dirty = false;

    std::uint64_t inFlightSaveRevision = 0;
    std::uint64_t queuedSaveRevision = 0;
    ChunkPriority queuedSavePriority = ChunkPriority::Normal;
    std::uint64_t inFlightLoadGeneration = 0;
    std::uint64_t inFlightLoadRevision = 0;
    std::uint64_t queuedLoadPriority =
        static_cast<std::uint64_t>(ChunkPriority::Normal);

    bool hasPersistedFile = false;
    ChunkPayloadKind persistedKind = ChunkPayloadKind::OctreeGzip;
    std::uint32_t persistedPayloadVersion = 1;
    std::uint64_t fileBytes = 0;
    std::uint32_t fileCrc32 = 0;

    std::uint64_t lastLoadedRevision = 0;
    ChunkPayloadKind lastLoadedKind = ChunkPayloadKind::OctreeGzip;
    ChunkError lastSaveError;
    ChunkError lastLoadError;
    std::uint64_t saveSuccessCount = 0;
    std::uint64_t saveFailureCount = 0;
    std::uint64_t loadSuccessCount = 0;
    std::uint64_t loadFailureCount = 0;
};
