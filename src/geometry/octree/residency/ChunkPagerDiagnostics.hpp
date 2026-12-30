#pragma once

#include <cstdint>

// Point-in-time pager diagnostics. Current fields describe live bounded state;
// peak fields are high-water marks since init. Counters are cumulative.
struct ChunkPagerDiagnostics {
    std::uint32_t saveWorkers = 0;
    std::uint32_t loadWorkers = 0;
    std::uint32_t queuedSaveJobs = 0;
    std::uint32_t queuedLoadJobs = 0;
    std::uint32_t activeSaveJobs = 0;
    std::uint32_t activeLoadJobs = 0;
    std::uint32_t peakActiveSaveJobs = 0;
    std::uint32_t peakActiveLoadJobs = 0;
    std::uint32_t pendingSaveNotices = 0;
    std::uint32_t pendingLoadNotices = 0;

    std::uint64_t saveReservedBytes = 0;
    std::uint64_t peakSaveReservedBytes = 0;
    std::uint64_t loadReservedBytes = 0;
    std::uint64_t peakLoadReservedBytes = 0;
    std::uint64_t saveSnapshotBytes = 0;
    std::uint64_t peakSaveSnapshotBytes = 0;
    std::uint64_t saveStoredBytes = 0;
    std::uint64_t peakSaveStoredBytes = 0;
    std::uint64_t loadStoredBytes = 0;
    std::uint64_t peakLoadStoredBytes = 0;
    std::uint64_t decodedStagingBytes = 0;
    std::uint64_t peakDecodedStagingBytes = 0;
    std::uint64_t compressionBufferBytes = 0;
    std::uint64_t peakCompressionBufferBytes = 0;
    std::uint32_t openFiles = 0;
    std::uint32_t peakOpenFiles = 0;

    std::uint64_t savesRequested = 0;
    std::uint64_t savesCoalesced = 0;
    std::uint64_t savesCompleted = 0;
    std::uint64_t savesFailed = 0;
    std::uint64_t savesCancelled = 0;
    std::uint64_t savesStaleCompletions = 0;
    std::uint64_t savesQueueFullRejections = 0;
    std::uint64_t savesBudgetDeferred = 0;
    std::uint64_t loadsRequested = 0;
    std::uint64_t loadsCoalesced = 0;
    std::uint64_t loadsCompleted = 0;
    std::uint64_t loadsFailed = 0;
    std::uint64_t loadsCancelled = 0;
    std::uint64_t loadsStaleDiscarded = 0;
    std::uint64_t loadsQueueFullRejections = 0;
    std::uint64_t loadsBudgetDeferred = 0;
    std::uint64_t scratchAdmissionFailures = 0;
    std::uint64_t scratchReservedBytes = 0;
    std::uint64_t totalBytesWritten = 0;
    std::uint64_t totalBytesRead = 0;

    std::uint64_t snapshotCaptures = 0;
    std::uint64_t totalSnapshotLockHoldNs = 0;
    std::uint64_t maxSnapshotLockHoldNs = 0;
};
