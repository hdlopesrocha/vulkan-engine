#pragma once

#include <array>
#include <cstdint>

#include "src/geometry/octree/residency/ChunkPageOutRefusalReason.hpp"

// Point-in-time persistence-aware residency diagnostics. Counts are derived
// from registered chunk records and pager counters without traversing octrees.
struct ChunkResidencyDiagnostics {
    std::uint64_t registeredChunks = 0;
    std::uint64_t residentChunks = 0;
    std::uint64_t dirtyChunks = 0;
    std::uint64_t savingChunks = 0;
    std::uint64_t cleanPersistedChunks = 0;
    std::uint64_t unloadingChunks = 0;
    std::uint64_t pagedOutChunks = 0;
    std::uint64_t loadingChunks = 0;
    std::uint64_t failedChunks = 0;

    std::uint64_t pinCount = 0;
    std::uint64_t activeUsers = 0;
    std::uint64_t readerGuards = 0;

    std::uint64_t queuedSaveJobs = 0;
    std::uint64_t activeSaveJobs = 0;
    std::uint64_t queuedLoadJobs = 0;
    std::uint64_t activeLoadJobs = 0;

    std::uint64_t savesRequested = 0;
    std::uint64_t savesCompleted = 0;
    std::uint64_t savesFailed = 0;
    std::uint64_t savesStale = 0;
    std::uint64_t revisionMismatches = 0;

    std::uint64_t pageOutAttempts = 0;
    std::uint64_t pageOutSuccesses = 0;
    std::uint64_t pendingPageOutRequests = 0;
    std::uint64_t pendingPageOutPreparing = 0;
    std::uint64_t pendingPageOutReadyToDetach = 0;
    std::uint64_t pendingPageOutAborts = 0;
    std::uint64_t pendingPageOutResetCancellations = 0;
    std::uint64_t pendingPageOutShutdownCancellations = 0;
    std::uint64_t pendingPageOutUnregisterCancellations = 0;
    std::uint64_t pendingPageOutGatePolls = 0;
    std::array<std::uint64_t, kChunkPageOutRefusalReasonCount>
        pageOutRefusalsByReason{};

    std::uint64_t pageInRequests = 0;
    std::uint64_t pageInCoalesced = 0;
    std::uint64_t pageInSuccesses = 0;
    std::uint64_t pageInFailures = 0;
    std::uint64_t pageInCancelled = 0;
    std::uint64_t pageInSuppressed = 0;

    std::uint64_t logicalResidentBytes = 0;
    std::uint64_t lastLogicalBytesRemoved = 0;
    std::uint64_t totalLogicalBytesRemoved = 0;
    std::uint64_t totalAllocatorBytesReleased = 0;
    std::uint64_t totalPayloadBytesReleased = 0;

    std::uint64_t task27TransientReservedBytes = 0;
    std::uint64_t task27PendingAdmissionBytes = 0;
    std::uint64_t task27ScratchAdmissionFailures = 0;

    std::uint64_t failedFileCount = 0;
    std::uint64_t missingFileCount = 0;
    std::uint64_t corruptFileCount = 0;

    std::uint64_t maintenanceRuns = 0;
    std::uint64_t maintenanceSavesRequested = 0;
    std::uint64_t maintenancePageOuts = 0;
    std::uint64_t maintenanceDeferredLoads = 0;
    std::uint64_t pressureLevel = 0;

    std::uint64_t treeLockWaitNanoseconds = 0;
    std::uint64_t treeLockHoldNanoseconds = 0;
    std::uint64_t totalAttachNanoseconds = 0;
    std::uint64_t totalDetachNanoseconds = 0;
};
