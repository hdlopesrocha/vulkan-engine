#include "src/geometry/octree/residency/ChunkPager.hpp"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>

#include "src/core/memory/MemoryAccounting.hpp"
#include "src/core/memory/MemoryAdmissionResult.hpp"
#include "src/core/memory/MemoryAllocationRequest.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/geometry/octree/residency/ChunkCodec.hpp"
#include "src/geometry/octree/residency/ChunkFileHeader.hpp"
#include "src/geometry/octree/residency/ChunkSnapshotBuilder.hpp"

struct ChunkPager::Impl {
    struct ScratchCharge {
        MemoryBudgetController* controller = nullptr;
        MemorySubsystem subsystem = MemorySubsystem::Streaming;
        MemoryRegionId region = kMemoryRegionGlobal;
        std::uint64_t bytes = 0;
        bool charged = false;
        ~ScratchCharge() { release(); }
        ScratchCharge() = default;
        ScratchCharge(const ScratchCharge&) = delete;
        ScratchCharge& operator=(const ScratchCharge&) = delete;
        void release() {
            if (!charged) return;
            charged = false;
            if (controller != nullptr && bytes > 0u) {
                controller->accounting().recordDeallocation(
                    bytes, bytes, bytes, MemoryCategory::Transient,
                    subsystem, region);
            }
            bytes = 0;
        }
    };

    struct SaveJob {
        ChunkKey key;
        ChunkPriority priority = ChunkPriority::Normal;
        std::uint64_t sequence = 0;
        std::shared_ptr<const ChunkSource> source;
        std::vector<std::uint64_t> waiters;
        std::uint64_t revision = 0;
        std::uint64_t reservedBytes = 0;
        std::unique_ptr<ScratchCharge> scratch;
        std::atomic<bool> cancel{false};
    };

    struct LoadJob {
        ChunkKey key;
        ChunkPriority priority = ChunkPriority::Normal;
        std::uint64_t sequence = 0;
        std::vector<std::uint64_t> waiters;
        std::uint64_t generation = 0;
        std::uint64_t revision = 0;
        std::uint64_t reservedBytes = 0;
        std::unique_ptr<ScratchCharge> scratch;
        std::atomic<bool> cancel{false};
    };

    struct Entry {
        ChunkLedgerState state;
        std::shared_ptr<const ChunkSource> source;
        std::shared_ptr<SaveJob> activeSave;
        std::shared_ptr<SaveJob> queuedSave;
        std::shared_ptr<LoadJob> activeLoad;
        std::shared_ptr<LoadJob> queuedLoad;
    };

    struct Ticket {
        bool isSave = false;
        ChunkKey key;
    };

    struct PendingLoad {
        ChunkLoadCompletion completion;
        std::uint64_t reservedBytes = 0;
        std::uint64_t stagingBytes = 0;
        std::unique_ptr<ScratchCharge> scratch;
    };

    std::shared_ptr<ChunkStore> store;
    ChunkPagerConfig config;
    MemoryBudgetController* memoryController = nullptr;
    MemorySubsystem scratchSubsystem = MemorySubsystem::Streaming;
    MemoryRegionId scratchRegion = kMemoryRegionGlobal;

    mutable std::mutex mutex;
    std::condition_variable cv;
    bool initialized = false;
    bool stopping = false;
    bool everStopped = false;
    std::vector<std::thread> saveThreads;
    std::vector<std::thread> loadThreads;

    std::unordered_map<ChunkKey, Entry, ChunkKey::Hash> entries;
    std::unordered_map<ChunkKey, std::shared_ptr<SaveJob>, ChunkKey::Hash> queuedSaves;
    std::unordered_map<ChunkKey, std::shared_ptr<SaveJob>, ChunkKey::Hash> activeSaves;
    std::unordered_map<ChunkKey, std::shared_ptr<LoadJob>, ChunkKey::Hash> queuedLoads;
    std::unordered_map<ChunkKey, std::shared_ptr<LoadJob>, ChunkKey::Hash> activeLoads;
    std::unordered_map<std::uint64_t, Ticket> tickets;
    std::deque<ChunkSaveCompletion> pendingSaveNotices;
    std::deque<PendingLoad> pendingLoadNotices;

    std::uint64_t nextTicketId = 1;
    std::uint64_t nextSequence = 1;
    std::uint64_t nextLoadGeneration = 1;

    static MemoryRequestPriority scratchPriority(ChunkPriority priority) {
        switch (priority) {
            case ChunkPriority::Background:
            case ChunkPriority::Prefetch:
                return MemoryRequestPriority::Background;
            case ChunkPriority::Normal:
                return MemoryRequestPriority::Normal;
            case ChunkPriority::High:
                return MemoryRequestPriority::High;
            case ChunkPriority::Critical:
                return MemoryRequestPriority::Emergency;
        }
        return MemoryRequestPriority::Normal;
    }

    bool chargeScratch(std::uint64_t bytes, ChunkPriority priority,
                       std::unique_ptr<ScratchCharge>& out) {
        out.reset();
        if (memoryController == nullptr) return true;
        MemoryAllocationRequest request;
        request.bytes = bytes;
        request.category = MemoryCategory::Transient;
        request.subsystem = scratchSubsystem;
        request.region = scratchRegion;
        request.priority = scratchPriority(priority);
        request.authoritative = false;
        request.reconstructible = false;
        request.allowEvictReconstructible = false;
        request.allowDetailReduction = false;
        request.deferrable = true;
        request.description = "chunk pager transient scratch";
        MemoryAdmissionResult admission = memoryController->admit(request);
        if (!admission.admitted()) return false;
        const std::uint64_t granted =
            std::min<std::uint64_t>(admission.grantedBytes, bytes);
        if (granted == 0u) {
            admission.reservation.cancel();
            return false;
        }
        admission.reservation.commit(granted, granted);
        auto charge = std::make_unique<ScratchCharge>();
        charge->controller = memoryController;
        charge->subsystem = scratchSubsystem;
        charge->region = scratchRegion;
        charge->bytes = granted;
        charge->charged = true;
        out = std::move(charge);
        return true;
    }

    std::uint64_t saveReservedBytes = 0;
    std::uint64_t loadReservedBytes = 0;
    std::uint64_t saveSnapshotBytes = 0;
    std::uint64_t saveStoredBytes = 0;
    std::uint64_t loadStoredBytes = 0;
    std::uint64_t decodedStagingBytes = 0;
    std::uint64_t compressionBufferBytes = 0;
    std::uint32_t openFiles = 0;
    ChunkPagerDiagnostics diag;

    explicit Impl(std::shared_ptr<ChunkStore> store_, ChunkPagerConfig config_)
        : store(std::move(store_)), config(std::move(config_)) {}

    static std::uint64_t saturatingSub(std::uint64_t value, std::uint64_t delta) {
        return delta >= value ? 0u : value - delta;
    }

    bool keyBoundsMatchStore(const ChunkSource& source) const {
        glm::vec3 expectedMin{0.0f};
        float expectedLength = 0.0f;
        ChunkResult bounds =
            store->boundsForKey(source.chunkKey(), expectedMin, expectedLength);
        if (!bounds.success) return false;
        const glm::vec3 actualMin = source.cubeMin();
        const float actualLength = source.cubeLength();
        return std::bit_cast<std::uint32_t>(actualMin.x) ==
                   std::bit_cast<std::uint32_t>(expectedMin.x) &&
               std::bit_cast<std::uint32_t>(actualMin.y) ==
                   std::bit_cast<std::uint32_t>(expectedMin.y) &&
               std::bit_cast<std::uint32_t>(actualMin.z) ==
                   std::bit_cast<std::uint32_t>(expectedMin.z) &&
               std::bit_cast<std::uint32_t>(actualLength) ==
                   std::bit_cast<std::uint32_t>(expectedLength);
    }

    void recordSnapshotLockLocked(std::uint64_t nanoseconds) {
        ++diag.snapshotCaptures;
        diag.totalSnapshotLockHoldNs += nanoseconds;
        diag.maxSnapshotLockHoldNs =
            std::max(diag.maxSnapshotLockHoldNs, nanoseconds);
    }

    void trackSaveSnapshotAdd(std::uint64_t bytes) {
        std::lock_guard<std::mutex> lock(mutex);
        saveSnapshotBytes += bytes;
        diag.peakSaveSnapshotBytes =
            std::max(diag.peakSaveSnapshotBytes, saveSnapshotBytes);
    }

    void trackSaveStoredAdd(std::uint64_t bytes) {
        std::lock_guard<std::mutex> lock(mutex);
        saveStoredBytes += bytes;
        diag.peakSaveStoredBytes =
            std::max(diag.peakSaveStoredBytes, saveStoredBytes);
    }

    void trackLoadStoredAdd(std::uint64_t bytes) {
        std::lock_guard<std::mutex> lock(mutex);
        loadStoredBytes += bytes;
        diag.peakLoadStoredBytes =
            std::max(diag.peakLoadStoredBytes, loadStoredBytes);
    }

    void trackDecodedStagingAdd(std::uint64_t bytes) {
        std::lock_guard<std::mutex> lock(mutex);
        decodedStagingBytes += bytes;
        diag.peakDecodedStagingBytes =
            std::max(diag.peakDecodedStagingBytes, decodedStagingBytes);
    }

    void trackCompressionAdd(std::uint64_t bytes) {
        std::lock_guard<std::mutex> lock(mutex);
        compressionBufferBytes += bytes;
        diag.peakCompressionBufferBytes =
            std::max(diag.peakCompressionBufferBytes, compressionBufferBytes);
    }

    void updatePeaksLocked() {
        diag.saveReservedBytes = saveReservedBytes;
        diag.peakSaveReservedBytes =
            std::max(diag.peakSaveReservedBytes, saveReservedBytes);
        diag.loadReservedBytes = loadReservedBytes;
        diag.peakLoadReservedBytes =
            std::max(diag.peakLoadReservedBytes, loadReservedBytes);
        diag.saveSnapshotBytes = saveSnapshotBytes;
        diag.peakSaveSnapshotBytes =
            std::max(diag.peakSaveSnapshotBytes, saveSnapshotBytes);
        diag.saveStoredBytes = saveStoredBytes;
        diag.peakSaveStoredBytes =
            std::max(diag.peakSaveStoredBytes, saveStoredBytes);
        diag.loadStoredBytes = loadStoredBytes;
        diag.peakLoadStoredBytes =
            std::max(diag.peakLoadStoredBytes, loadStoredBytes);
        diag.decodedStagingBytes = decodedStagingBytes;
        diag.peakDecodedStagingBytes =
            std::max(diag.peakDecodedStagingBytes, decodedStagingBytes);
        diag.compressionBufferBytes = compressionBufferBytes;
        diag.peakCompressionBufferBytes =
            std::max(diag.peakCompressionBufferBytes, compressionBufferBytes);
        diag.openFiles = openFiles;
        diag.peakOpenFiles = std::max(diag.peakOpenFiles, openFiles);
    }

    bool acquireOpenFilePermit(const std::atomic<bool>& cancel) {
        std::unique_lock<std::mutex> lock(mutex);
        while (!stopping && !cancel.load(std::memory_order_relaxed)) {
            if (openFiles < config.maxOpenFiles) {
                ++openFiles;
                diag.peakOpenFiles = std::max(diag.peakOpenFiles, openFiles);
                return true;
            }
            cv.wait(lock);
        }
        return false;
    }

    void releaseOpenFilePermit() {
        std::lock_guard<std::mutex> lock(mutex);
        if (openFiles > 0u) --openFiles;
        cv.notify_all();
    }

    std::uint64_t nextTicketLocked() { return nextTicketId++; }
    std::uint64_t nextSequenceLocked() { return nextSequence++; }

    void saveWorkerMain() {
        for (;;) {
            std::shared_ptr<SaveJob> job = acquireSaveJob();
            if (!job) break;
            processSaveJob(job);
        }
    }

    void loadWorkerMain() {
        for (;;) {
            std::shared_ptr<LoadJob> job = acquireLoadJob();
            if (!job) break;
            processLoadJob(job);
        }
    }

    std::shared_ptr<SaveJob> acquireSaveJob() {
        std::unique_lock<std::mutex> lock(mutex);
        for (;;) {
            if (stopping) return nullptr;
            std::shared_ptr<SaveJob> best;
            for (const auto& [key, job] : queuedSaves) {
                if (activeSaves.find(key) != activeSaves.end()) continue;
                if (!best ||
                    static_cast<std::uint8_t>(job->priority) >
                        static_cast<std::uint8_t>(best->priority) ||
                    (job->priority == best->priority &&
                     job->sequence < best->sequence)) {
                    best = job;
                }
            }
            if (!best) {
                cv.wait(lock);
                continue;
            }
            const std::uint64_t reservation = config.saveJobReservationBytes();
            if (saveReservedBytes > config.maxSaveScratchBytes ||
                reservation > config.maxSaveScratchBytes - saveReservedBytes) {
                ++diag.savesBudgetDeferred;
                cv.wait(lock);
                continue;
            }
            auto entryIt = entries.find(best->key);
            if (entryIt == entries.end()) {
                ++diag.savesFailed;
                queuedSaves.erase(best->key);
                continue;
            }
            std::unique_ptr<ScratchCharge> scratch;
            if (memoryController != nullptr &&
                !chargeScratch(reservation, best->priority, scratch)) {
                ++diag.savesBudgetDeferred;
                ++diag.scratchAdmissionFailures;
                updatePeaksLocked();
                cv.wait_for(lock, std::chrono::milliseconds(2));
                continue;
            }
            Entry& entry = entryIt->second;
            queuedSaves.erase(best->key);
            entry.queuedSave.reset();
            entry.activeSave = best;
            activeSaves[best->key] = best;
            best->reservedBytes = reservation;
            best->scratch = std::move(scratch);
            saveReservedBytes += reservation;
            best->revision = entry.state.currentRevision;
            entry.state.inFlightSaveRevision = best->revision;
            entry.state.saveState = ChunkSaveState::Saving;
            entry.state.queuedSaveRevision = 0;
            diag.peakActiveSaveJobs =
                std::max<std::uint32_t>(diag.peakActiveSaveJobs,
                                        static_cast<std::uint32_t>(activeSaves.size()));
            updatePeaksLocked();
            return best;
        }
    }

    std::shared_ptr<LoadJob> acquireLoadJob() {
        std::unique_lock<std::mutex> lock(mutex);
        for (;;) {
            if (stopping) return nullptr;
            std::shared_ptr<LoadJob> best;
            for (const auto& [key, job] : queuedLoads) {
                if (activeLoads.find(key) != activeLoads.end()) continue;
                if (!best ||
                    static_cast<std::uint8_t>(job->priority) >
                        static_cast<std::uint8_t>(best->priority) ||
                    (job->priority == best->priority &&
                     job->sequence < best->sequence)) {
                    best = job;
                }
            }
            if (!best) {
                cv.wait(lock);
                continue;
            }
            const std::uint64_t reservation = config.loadJobReservationBytes();
            if (loadReservedBytes > config.maxLoadScratchBytes ||
                reservation > config.maxLoadScratchBytes - loadReservedBytes) {
                ++diag.loadsBudgetDeferred;
                cv.wait(lock);
                continue;
            }
            auto entryIt = entries.find(best->key);
            if (entryIt == entries.end()) {
                ++diag.loadsFailed;
                queuedLoads.erase(best->key);
                continue;
            }
            std::unique_ptr<ScratchCharge> scratch;
            if (memoryController != nullptr &&
                !chargeScratch(reservation, best->priority, scratch)) {
                ++diag.loadsBudgetDeferred;
                ++diag.scratchAdmissionFailures;
                updatePeaksLocked();
                cv.wait_for(lock, std::chrono::milliseconds(2));
                continue;
            }
            Entry& entry = entryIt->second;
            queuedLoads.erase(best->key);
            entry.queuedLoad.reset();
            entry.activeLoad = best;
            activeLoads[best->key] = best;
            best->reservedBytes = reservation;
            best->scratch = std::move(scratch);
            loadReservedBytes += reservation;
            best->generation = nextLoadGeneration++;
            entry.state.loadState = ChunkLoadState::Loading;
            entry.state.inFlightLoadGeneration = best->generation;
            entry.state.inFlightLoadRevision = 0;
            diag.peakActiveLoadJobs =
                std::max<std::uint32_t>(diag.peakActiveLoadJobs,
                                        static_cast<std::uint32_t>(activeLoads.size()));
            updatePeaksLocked();
            return best;
        }
    }

    bool pushSaveNotice(ChunkSaveCompletion completion) {
        std::unique_lock<std::mutex> lock(mutex);
        while (!stopping &&
               pendingSaveNotices.size() >= config.maxCompletedSaveNotices)
            cv.wait(lock);
        if (stopping) return false;
        pendingSaveNotices.push_back(std::move(completion));
        return true;
    }

    bool pushLoadNotice(ChunkLoadCompletion completion,
                        std::uint64_t reservedBytes, std::uint64_t stagingBytes,
                        std::unique_ptr<ScratchCharge> scratch = nullptr) {
        std::unique_lock<std::mutex> lock(mutex);
        while (!stopping &&
               pendingLoadNotices.size() >= config.maxCompletedLoadNotices)
            cv.wait(lock);
        if (stopping) return false;
        PendingLoad pending;
        pending.completion = std::move(completion);
        pending.reservedBytes = reservedBytes;
        pending.stagingBytes = stagingBytes;
        pending.scratch = std::move(scratch);
        pendingLoadNotices.push_back(std::move(pending));
        return true;
    }

    void processSaveJob(const std::shared_ptr<SaveJob>& job) {
        ChunkResult result = ChunkResult::ok();
        bool published = false;
        ChunkFileHeader::Spec publishedSpec;
        std::uint64_t snapshotTrackedBytes = 0;
        std::uint64_t storedTrackedBytes = 0;
        bool trackedSnapshot = false;
        bool trackedStored = false;
        bool compressionTracked = false;
        bool permitHeld = false;
        try {
            ChunkSnapshot snapshot;
            ChunkEncodedPayload encoded;
            if (job->cancel.load(std::memory_order_relaxed)) {
                result = ChunkResult::fail(ChunkErrorCode::Cancelled,
                                           "save cancelled before snapshot",
                                           job->key, job->revision);
            }
            if (result.success) {
                std::uint64_t lockNs = 0;
                result = ChunkSnapshotBuilder::snapshotFromSource(
                    *job->source, job->revision, config.codec, snapshot,
                    &lockNs, &job->cancel);
                if (lockNs > 0u || result.success) {
                    std::lock_guard<std::mutex> lock(mutex);
                    recordSnapshotLockLocked(lockNs);
                }
                if (result.success) {
                    snapshotTrackedBytes = snapshot.estimatedBytes();
                    trackSaveSnapshotAdd(snapshotTrackedBytes);
                    trackedSnapshot = true;
                }
            }
            if (result.success &&
                job->cancel.load(std::memory_order_relaxed)) {
                result = ChunkResult::fail(ChunkErrorCode::Cancelled,
                                           "save cancelled before encode", job->key,
                                           job->revision);
            }
            if (result.success) {
                if (snapshot.payloadKind == ChunkPayloadKind::OctreeGzip) {
                    trackCompressionAdd(config.codec.gzipBufferBytes);
                    compressionTracked = true;
                }
                result =
                    ChunkCodec::encode(snapshot, config.codec, encoded,
                                       &job->cancel);
                if (compressionTracked) {
                    compressionTracked = false;
                    trackCompressionRemoveOutsideLock(
                        snapshot.payloadKind == ChunkPayloadKind::OctreeGzip
                            ? config.codec.gzipBufferBytes
                            : 0u);
                }
                if (result.success) {
                    storedTrackedBytes = encoded.storedBytes.size();
                    trackSaveStoredAdd(storedTrackedBytes);
                    trackedStored = true;
                }
            }
            if (result.success) {
                ChunkFileHeader::Spec spec;
                spec.containerVersion = ChunkFileHeader::kContainerVersion;
                spec.flags = encoded.hasNodeVersions
                                 ? ChunkFileHeader::kFlagHasNodeVersions
                                 : 0u;
                spec.payloadKind = encoded.payloadKind;
                spec.payloadVersion = encoded.payloadVersion;
                spec.layerId = job->key.layerId;
                spec.chunkLevel = job->key.chunkLevel;
                spec.gridX = job->key.gridX;
                spec.gridY = job->key.gridY;
                spec.gridZ = job->key.gridZ;
                spec.cubeMin = snapshot.cubeMin;
                spec.cubeLength = snapshot.cubeLength;
                spec.worldIdHash = job->key.worldIdHash;
                spec.chunkRevision = job->revision;
                spec.nodeCount = encoded.nodeCount;
                spec.uncompressedBytes = encoded.uncompressedBytes;
                spec.storedBytes = encoded.storedBytes.size();
                spec.codec = encoded.codec;
                spec.codecFlags = encoded.codecFlags;
                spec.payloadCrc32 = encoded.payloadCrc32;
                const ChunkFileHeader header = ChunkFileHeader::fromSpec(spec);
                permitHeld = acquireOpenFilePermit(job->cancel);
                if (!permitHeld) {
                    result = ChunkResult::fail(
                        ChunkErrorCode::Cancelled,
                        "save cancelled/stopped before publication", job->key,
                        job->revision);
                } else {
                    const auto guard = [this, &job]() -> ChunkResult {
                        if (job->cancel.load(std::memory_order_relaxed))
                            return ChunkResult::fail(
                                ChunkErrorCode::Cancelled,
                                "save cancelled before atomic publish",
                                job->key, job->revision);
                        std::lock_guard<std::mutex> lock(mutex);
                        if (stopping)
                            return ChunkResult::fail(
                                ChunkErrorCode::Cancelled,
                                "pager stopping before atomic publish",
                                job->key, job->revision);
                        const auto it = entries.find(job->key);
                        if (it == entries.end())
                            return ChunkResult::fail(
                                ChunkErrorCode::InternalError,
                                "save ledger entry disappeared", job->key,
                                job->revision);
                        if (it->second.state.persistedRevision > job->revision)
                            return ChunkResult::fail(
                                ChunkErrorCode::StaleRevision,
                                "older revision cannot overwrite newer durable file",
                                job->key, job->revision);
                        return ChunkResult::ok();
                    };
                    result = store->publishChunk(
                        job->key, header, encoded.storedBytes, guard,
                        config.syncFile, config.syncDirectory);
                    if (result.success) {
                        published = true;
                        publishedSpec = spec;
                    }
                    releaseOpenFilePermit();
                    permitHeld = false;
                }
            }
        } catch (const std::bad_alloc&) {
            result = ChunkResult::fail(
                ChunkErrorCode::MemoryBudgetUnavailable,
                "allocation failed during save job", job->key, job->revision);
        } catch (const std::exception& exception) {
            result = ChunkResult::fail(ChunkErrorCode::InternalError,
                                       exception.what(), job->key, job->revision);
        } catch (...) {
            result = ChunkResult::fail(ChunkErrorCode::InternalError,
                                       "unknown error during save job", job->key,
                                       job->revision);
        }
        if (permitHeld) {
            releaseOpenFilePermit();
            permitHeld = false;
        }
        if (compressionTracked) {
            compressionTracked = false;
            trackCompressionRemoveOutsideLock(config.codec.gzipBufferBytes);
        }
        finalizeSave(job, result, published, publishedSpec,
                     trackedSnapshot ? snapshotTrackedBytes : 0u,
                     trackedStored ? storedTrackedBytes : 0u);
    }

    void trackCompressionRemoveOutsideLock(std::uint64_t bytes) {
        if (bytes == 0u) return;
        std::lock_guard<std::mutex> lock(mutex);
        compressionBufferBytes = saturatingSub(compressionBufferBytes, bytes);
    }

    void finalizeSave(const std::shared_ptr<SaveJob>& job,
                      const ChunkResult& result, bool published,
                      const ChunkFileHeader::Spec& publishedSpec,
                      std::uint64_t snapshotBytes, std::uint64_t storedBytes) {
        ChunkSaveCompletion completion;
        bool deliver = false;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (job->scratch) job->scratch->release();
            job->scratch.reset();
            saveSnapshotBytes = saturatingSub(saveSnapshotBytes, snapshotBytes);
            saveStoredBytes = saturatingSub(saveStoredBytes, storedBytes);
            saveReservedBytes = saturatingSub(saveReservedBytes, job->reservedBytes);
            const auto activeIt = activeSaves.find(job->key);
            if (activeIt != activeSaves.end() && activeIt->second == job)
                activeSaves.erase(activeIt);
            const auto entryIt = entries.find(job->key);
            if (entryIt == entries.end() ||
                entryIt->second.activeSave != job) {
                updatePeaksLocked();
                cv.notify_all();
                return;
            }
            Entry& entry = entryIt->second;
            entry.activeSave.reset();
            entry.state.inFlightSaveRevision = 0;
            ChunkError error = result.success
                                   ? ChunkError::success()
                                   : result.error;
            if (error.key == ChunkKey{}) error.key = job->key;
            if (error.revision == 0u) error.revision = job->revision;
            bool stale = false;
            if (result.success && published) {
                entry.state.persistedRevision =
                    std::max(entry.state.persistedRevision, job->revision);
                entry.state.hasPersistedFile = true;
                entry.state.persistedKind = publishedSpec.payloadKind;
                entry.state.persistedPayloadVersion = publishedSpec.payloadVersion;
                entry.state.fileBytes =
                    static_cast<std::uint64_t>(ChunkFileHeader::kFixedHeaderBytes) +
                    publishedSpec.storedBytes;
                entry.state.fileCrc32 = publishedSpec.payloadCrc32;
                entry.state.saveSuccessCount += 1u;
                entry.state.lastSaveError = ChunkError::success();
                ++diag.savesCompleted;
                diag.totalBytesWritten += entry.state.fileBytes;
                stale = entry.state.currentRevision > job->revision;
                if (stale) ++diag.savesStaleCompletions;
            } else {
                entry.state.lastSaveError = error;
                entry.state.saveFailureCount += 1u;
                if (error.code == ChunkErrorCode::Cancelled) {
                    ++diag.savesCancelled;
                } else {
                    ++diag.savesFailed;
                }
            }
            entry.state.dirty =
                entry.state.currentRevision > entry.state.persistedRevision;
            if (entry.state.dirty)
                entry.state.saveState = ChunkSaveState::Dirty;
            else if (entry.state.persistedRevision > 0u &&
                     entry.state.persistedRevision ==
                         entry.state.currentRevision)
                entry.state.saveState = ChunkSaveState::Clean;
            else
                entry.state.saveState =
                    result.success && published ? ChunkSaveState::Clean
                                                : ChunkSaveState::Dirty;
            if (entry.queuedSave)
                entry.state.saveState = ChunkSaveState::Queued;
            completion.key = job->key;
            completion.revision = job->revision;
            completion.persistedRevision = entry.state.persistedRevision;
            completion.success = result.success && published;
            completion.published = published;
            completion.cancelled = error.code == ChunkErrorCode::Cancelled;
            completion.stale = stale;
            completion.kind = published ? publishedSpec.payloadKind
                                        : entry.state.persistedKind;
            completion.fileBytes = published ? entry.state.fileBytes : 0u;
            completion.payloadCrc32 =
                published ? publishedSpec.payloadCrc32 : 0u;
            completion.error = error;
            for (std::uint64_t ticket : job->waiters) {
                const auto ticketIt = tickets.find(ticket);
                if (ticketIt == tickets.end()) continue;
                completion.requestIds.push_back(ticket);
                tickets.erase(ticketIt);
            }
            deliver = !completion.requestIds.empty();
            updatePeaksLocked();
            cv.notify_all();
        }
        if (deliver) pushSaveNotice(std::move(completion));
    }

    void processLoadJob(const std::shared_ptr<LoadJob>& job) {
        ChunkResult result = ChunkResult::ok();
        ChunkFileHeader header;
        ChunkSnapshot snapshot;
        std::uint64_t storedTrackedBytes = 0;
        std::uint64_t stagingTrackedBytes = 0;
        bool trackedStored = false;
        bool trackedStaging = false;
        bool compressionTracked = false;
        bool permitHeld = false;
        try {
            if (job->cancel.load(std::memory_order_relaxed)) {
                result = ChunkResult::fail(ChunkErrorCode::Cancelled,
                                           "load cancelled before read", job->key);
            }
            if (result.success) {
                permitHeld = acquireOpenFilePermit(job->cancel);
                if (!permitHeld) {
                    result = ChunkResult::fail(
                        ChunkErrorCode::Cancelled,
                        "load cancelled/stopped before file open", job->key);
                } else {
                    std::vector<std::uint8_t> storedPayload;
                    result =
                        store->readChunk(job->key, config.codec, header,
                                         storedPayload);
                    releaseOpenFilePermit();
                    permitHeld = false;
                    if (result.success) {
                        std::lock_guard<std::mutex> lock(mutex);
                        const auto entryIt = entries.find(job->key);
                        if (entryIt != entries.end()) {
                            entryIt->second.state.inFlightLoadRevision =
                                header.spec().chunkRevision;
                            job->revision = header.spec().chunkRevision;
                        }
                    }
                    if (result.success) {
                        storedTrackedBytes = storedPayload.size();
                        trackLoadStoredAdd(storedTrackedBytes);
                        trackedStored = true;
                        const bool gzip =
                            header.spec().payloadKind ==
                            ChunkPayloadKind::OctreeGzip;
                        if (gzip) {
                            trackCompressionAdd(config.codec.gzipBufferBytes);
                            compressionTracked = true;
                        }
                        result = ChunkCodec::decode(
                            header, storedPayload.data(), storedPayload.size(),
                            config.codec, snapshot, &job->cancel);
                        if (compressionTracked) {
                            compressionTracked = false;
                            trackCompressionRemoveOutsideLock(
                                config.codec.gzipBufferBytes);
                        }
                        if (result.success) {
                            stagingTrackedBytes = snapshot.estimatedBytes();
                            trackDecodedStagingAdd(stagingTrackedBytes);
                            trackedStaging = true;
                        }
                    }
                }
            }
        } catch (const std::bad_alloc&) {
            result = ChunkResult::fail(
                ChunkErrorCode::MemoryBudgetUnavailable,
                "allocation failed during load job", job->key, job->revision);
        } catch (const std::exception& exception) {
            result = ChunkResult::fail(ChunkErrorCode::InternalError,
                                       exception.what(), job->key, job->revision);
        } catch (...) {
            result = ChunkResult::fail(ChunkErrorCode::InternalError,
                                       "unknown error during load job", job->key,
                                       job->revision);
        }
        if (permitHeld) {
            releaseOpenFilePermit();
            permitHeld = false;
        }
        if (compressionTracked) {
            compressionTracked = false;
            trackCompressionRemoveOutsideLock(config.codec.gzipBufferBytes);
        }
        ChunkLoadCompletion completion;
        bool keepReservation = false;
        finalizeLoad(job, result, header, snapshot, trackedStored ? storedTrackedBytes : 0u,
                     trackedStaging ? stagingTrackedBytes : 0u, completion,
                     keepReservation);
        const std::uint64_t reserved = job->reservedBytes;
        if (keepReservation) {
            const bool pushed = pushLoadNotice(
                std::move(completion), reserved,
                trackedStaging ? stagingTrackedBytes : 0u,
                std::move(job->scratch));
            if (!pushed) {
                releaseLoadReservationAndStaging(
                    reserved, trackedStaging ? stagingTrackedBytes : 0u);
            }
        } else if (!completion.requestIds.empty()) {
            pushLoadNotice(std::move(completion), 0u, 0u);
        }
    }

    void releaseLoadReservationAndStaging(std::uint64_t reserved,
                                          std::uint64_t staging) {
        std::lock_guard<std::mutex> lock(mutex);
        loadReservedBytes = saturatingSub(loadReservedBytes, reserved);
        decodedStagingBytes = saturatingSub(decodedStagingBytes, staging);
        updatePeaksLocked();
        cv.notify_all();
    }

    void finalizeLoad(const std::shared_ptr<LoadJob>& job,
                      ChunkResult result, const ChunkFileHeader& header,
                      ChunkSnapshot& snapshot, std::uint64_t storedBytes,
                      std::uint64_t stagingBytes,
                      ChunkLoadCompletion& completion, bool& keepReservation) {
        std::lock_guard<std::mutex> lock(mutex);
        const auto activeIt = activeLoads.find(job->key);
        if (activeIt != activeLoads.end() && activeIt->second == job)
            activeLoads.erase(activeIt);
        auto entryIt = entries.find(job->key);
        const bool entryMatches =
            entryIt != entries.end() && entryIt->second.activeLoad == job;
        bool stale = false;
        bool deliveredSuccess = false;
        if (result.success &&
            (job->cancel.load(std::memory_order_relaxed) || stopping)) {
            result = ChunkResult::fail(ChunkErrorCode::Cancelled,
                                       "load discarded on cancellation/shutdown",
                                       job->key, header.spec().chunkRevision);
        }
        if (result.success) {
            ChunkError staleError;
            if (entryMatches) {
                const ChunkLedgerState& state = entryIt->second.state;
                if (state.sourceRegistered && state.currentRevision > 0u &&
                    state.currentRevision > header.spec().chunkRevision) {
                    stale = true;
                    staleError = ChunkError::failure(
                        ChunkErrorCode::LoadStale,
                        "persisted revision is older than local current revision",
                        job->key, header.spec().chunkRevision);
                }
            }
            if (stale) {
                result = ChunkResult::fail(staleError);
            }
        }
        if (entryMatches) {
            Entry& entry = entryIt->second;
            entry.activeLoad.reset();
            entry.state.inFlightLoadGeneration = 0;
            entry.state.inFlightLoadRevision = 0;
            ChunkError error = result.success ? ChunkError::success()
                                              : result.error;
            if (error.key == ChunkKey{}) error.key = job->key;
            if (error.revision == 0u && !result.success)
                error.revision = header.spec().chunkRevision;
            if (result.success) {
                entry.state.loadState = ChunkLoadState::Completed;
                entry.state.lastLoadedRevision = header.spec().chunkRevision;
                entry.state.lastLoadedKind = header.spec().payloadKind;
                entry.state.lastLoadError = ChunkError::success();
                entry.state.loadSuccessCount += 1u;
                entry.state.persistedRevision =
                    std::max(entry.state.persistedRevision,
                             header.spec().chunkRevision);
                entry.state.hasPersistedFile = true;
                entry.state.persistedKind = header.spec().payloadKind;
                entry.state.persistedPayloadVersion = header.spec().payloadVersion;
                entry.state.fileBytes =
                    static_cast<std::uint64_t>(ChunkFileHeader::kFixedHeaderBytes) +
                    header.spec().storedBytes;
                entry.state.fileCrc32 = header.spec().payloadCrc32;
                entry.state.dirty =
                    entry.state.sourceRegistered &&
                    entry.state.currentRevision > entry.state.persistedRevision;
                ++diag.loadsCompleted;
                diag.totalBytesRead += entry.state.fileBytes;
                deliveredSuccess = true;
            } else {
                entry.state.lastLoadError = error;
                entry.state.loadFailureCount += 1u;
                if (stale) {
                    ++diag.loadsStaleDiscarded;
                    entry.state.loadState = ChunkLoadState::Failed;
                } else if (error.code == ChunkErrorCode::Cancelled) {
                    ++diag.loadsCancelled;
                    entry.state.loadState = ChunkLoadState::Idle;
                } else {
                    ++diag.loadsFailed;
                    entry.state.loadState = ChunkLoadState::Failed;
                }
            }
        } else {
            if (result.success) {
                // A load can be requested for a valid manifest key without a
                // registered source; preserve the result rather than failing.
                deliveredSuccess = true;
                ++diag.loadsCompleted;
                diag.totalBytesRead +=
                    static_cast<std::uint64_t>(ChunkFileHeader::kFixedHeaderBytes) +
                    header.spec().storedBytes;
            } else if (result.error.code == ChunkErrorCode::Cancelled) {
                ++diag.loadsCancelled;
            } else {
                ++diag.loadsFailed;
            }
        }
        completion.key = job->key;
        completion.revision = header.spec().chunkRevision;
        completion.success = result.success;
        completion.stale = stale;
        completion.cancelled = result.error.code == ChunkErrorCode::Cancelled;
        completion.kind = header.spec().payloadKind;
        completion.fileBytes =
            result.success
                ? static_cast<std::uint64_t>(ChunkFileHeader::kFixedHeaderBytes) +
                      header.spec().storedBytes
                : 0u;
        completion.payloadCrc32 =
            result.success ? header.spec().payloadCrc32 : 0u;
        ChunkError error = result.success ? ChunkError::success() : result.error;
        if (error.key == ChunkKey{}) error.key = job->key;
        completion.error = error;
        for (std::uint64_t ticket : job->waiters) {
            const auto ticketIt = tickets.find(ticket);
            if (ticketIt == tickets.end()) continue;
            completion.requestIds.push_back(ticket);
            tickets.erase(ticketIt);
        }
        if (result.success && !completion.requestIds.empty() && !stopping &&
            deliveredSuccess) {
            completion.snapshot = std::move(snapshot);
            keepReservation = true;
        } else {
            snapshot = ChunkSnapshot();
            loadReservedBytes = saturatingSub(loadReservedBytes, job->reservedBytes);
            decodedStagingBytes = saturatingSub(decodedStagingBytes, stagingBytes);
            if (job->scratch) job->scratch->release();
            job->scratch.reset();
        }
        loadStoredBytes = saturatingSub(loadStoredBytes, storedBytes);
        updatePeaksLocked();
        cv.notify_all();
    }

    void enqueueQueuedSaveLocked(const std::shared_ptr<SaveJob>& job) {
        queuedSaves[job->key] = job;
        auto entryIt = entries.find(job->key);
        if (entryIt != entries.end()) {
            entryIt->second.queuedSave = job;
            entryIt->second.state.queuedSaveRevision =
                entryIt->second.state.currentRevision;
            entryIt->second.state.queuedSavePriority = job->priority;
        }
    }

    void enqueueQueuedLoadLocked(const std::shared_ptr<LoadJob>& job) {
        queuedLoads[job->key] = job;
        auto entryIt = entries.find(job->key);
        if (entryIt != entries.end()) {
            entryIt->second.queuedLoad = job;
            entryIt->second.state.queuedLoadPriority =
                static_cast<std::uint64_t>(job->priority);
            entryIt->second.state.loadState = ChunkLoadState::Queued;
        }
    }

    void cancelQueuedLocked(const std::shared_ptr<SaveJob>& job, Entry& entry) {
        for (std::uint64_t ticket : job->waiters) {
            const auto ticketIt = tickets.find(ticket);
            if (ticketIt != tickets.end()) tickets.erase(ticketIt);
        }
        job->cancel.store(true, std::memory_order_relaxed);
        entry.queuedSave.reset();
        entry.state.queuedSaveRevision = 0;
        entry.state.dirty = entry.state.currentRevision > entry.state.persistedRevision;
        entry.state.saveState = entry.state.dirty
                                    ? ChunkSaveState::Dirty
                                    : ChunkSaveState::Clean;
        ++diag.savesCancelled;
    }

    void cancelQueuedLoadLocked(const std::shared_ptr<LoadJob>& job, Entry& entry) {
        for (std::uint64_t ticket : job->waiters) {
            const auto ticketIt = tickets.find(ticket);
            if (ticketIt != tickets.end()) tickets.erase(ticketIt);
        }
        job->cancel.store(true, std::memory_order_relaxed);
        entry.queuedLoad.reset();
        entry.state.loadState = ChunkLoadState::Idle;
        ++diag.loadsCancelled;
    }
};

ChunkPager::ChunkPager(std::shared_ptr<ChunkStore> store,
                       const ChunkPagerConfig& config)
    : impl_(std::make_unique<Impl>(std::move(store), config)) {}

ChunkPager::~ChunkPager() { stop(); }

ChunkResult ChunkPager::init() {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (impl_->initialized)
        return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                 "pager already initialized");
    if (impl_->everStopped)
        return ChunkResult::fail(ChunkErrorCode::PagerStopped,
                                 "pager was stopped");
    if (!impl_->store)
        return ChunkResult::fail(ChunkErrorCode::InvalidArgument,
                                 "pager has no chunk store");
    const ChunkError configError = impl_->config.validate();
    if (!configError.ok()) return ChunkResult::fail(configError);
    impl_->initialized = true;
    impl_->stopping = false;
    try {
        impl_->saveThreads.reserve(impl_->config.saveWorkers);
        impl_->loadThreads.reserve(impl_->config.loadWorkers);
        for (std::uint32_t i = 0; i < impl_->config.saveWorkers; ++i)
            impl_->saveThreads.emplace_back([this]() { impl_->saveWorkerMain(); });
        for (std::uint32_t i = 0; i < impl_->config.loadWorkers; ++i)
            impl_->loadThreads.emplace_back([this]() { impl_->loadWorkerMain(); });
    } catch (const std::exception& exception) {
        impl_->stopping = true;
        impl_->initialized = false;
        return ChunkResult::fail(ChunkErrorCode::InternalError,
                                 std::string("cannot start pager workers: ") +
                                     exception.what());
    }
    return ChunkResult::ok();
}

ChunkResult ChunkPager::registerSource(const ChunkSource& source) {
    if (!source.valid())
        return ChunkResult::fail(ChunkErrorCode::InvalidArgument,
                                 "invalid chunk source", source.chunkKey());
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (!impl_->initialized || impl_->stopping)
        return ChunkResult::fail(ChunkErrorCode::PagerStopped,
                                 "pager is not running", source.chunkKey());
    ChunkError keyError = impl_->store->validateKey(source.chunkKey());
    if (!keyError.ok()) return ChunkResult::fail(keyError);
    if (!impl_->keyBoundsMatchStore(source))
        return ChunkResult::fail(
            ChunkErrorCode::BoundsMismatch,
            "chunk source cube bounds do not match manifest lattice key",
            source.chunkKey());
    auto it = impl_->entries.find(source.chunkKey());
    if (it == impl_->entries.end()) {
        Impl::Entry entry;
        entry.state.key = source.chunkKey();
        entry.state.sourceRegistered = true;
        entry.state.currentRevision = 1;
        entry.state.persistedRevision = 0;
        entry.state.saveState = ChunkSaveState::Dirty;
        entry.state.dirty = true;
        entry.state.loadState = ChunkLoadState::Idle;
        entry.source = std::make_shared<ChunkSource>(source);
        impl_->entries.emplace(source.chunkKey(), std::move(entry));
        return ChunkResult::ok();
    }
    Impl::Entry& entry = it->second;
    if (entry.state.sourceRegistered)
        return ChunkResult::fail(ChunkErrorCode::AlreadyRegistered,
                                 "chunk source already registered",
                                 source.chunkKey());
    entry.source = std::make_shared<ChunkSource>(source);
    entry.state.key = source.chunkKey();
    entry.state.sourceRegistered = true;
    if (entry.state.currentRevision == 0u)
        entry.state.currentRevision =
            std::max<std::uint64_t>(1u, entry.state.persistedRevision);
    entry.state.dirty =
        entry.state.currentRevision > entry.state.persistedRevision;
    entry.state.saveState = entry.state.dirty ? ChunkSaveState::Dirty
                                              : ChunkSaveState::Clean;
    return ChunkResult::ok();
}

ChunkResult ChunkPager::unregisterSource(const ChunkKey& key) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto it = impl_->entries.find(key);
    if (it == impl_->entries.end()) return ChunkResult::ok();
    for (auto ticketIt = impl_->tickets.begin();
         ticketIt != impl_->tickets.end();) {
        if (ticketIt->second.key == key) {
            ticketIt = impl_->tickets.erase(ticketIt);
        } else {
            ++ticketIt;
        }
    }
    const auto queuedSaveIt = impl_->queuedSaves.find(key);
    if (queuedSaveIt != impl_->queuedSaves.end()) {
        if (queuedSaveIt->second)
            queuedSaveIt->second->cancel.store(true, std::memory_order_relaxed);
        impl_->queuedSaves.erase(queuedSaveIt);
    }
    const auto queuedLoadIt = impl_->queuedLoads.find(key);
    if (queuedLoadIt != impl_->queuedLoads.end()) {
        if (queuedLoadIt->second)
            queuedLoadIt->second->cancel.store(true, std::memory_order_relaxed);
        impl_->queuedLoads.erase(queuedLoadIt);
    }
    const auto activeSaveIt = impl_->activeSaves.find(key);
    if (activeSaveIt != impl_->activeSaves.end()) {
        if (activeSaveIt->second)
            activeSaveIt->second->cancel.store(true, std::memory_order_relaxed);
        impl_->activeSaves.erase(activeSaveIt);
    }
    const auto activeLoadIt = impl_->activeLoads.find(key);
    if (activeLoadIt != impl_->activeLoads.end()) {
        if (activeLoadIt->second)
            activeLoadIt->second->cancel.store(true, std::memory_order_relaxed);
        impl_->activeLoads.erase(activeLoadIt);
    }
    impl_->entries.erase(it);
    impl_->cv.notify_all();
    return ChunkResult::ok();
}

void ChunkPager::setMemoryAccount(MemoryBudgetController* controller,
                                  MemorySubsystem subsystem,
                                  MemoryRegionId region) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->memoryController = controller;
    impl_->scratchSubsystem = subsystem;
    impl_->scratchRegion = region;
}

ChunkResult ChunkPager::markDirty(const ChunkKey& key,
                                  std::uint64_t* outRevision) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (!impl_->initialized || impl_->stopping)
        return ChunkResult::fail(ChunkErrorCode::PagerStopped,
                                 "pager is not running", key);
    auto it = impl_->entries.find(key);
    if (it == impl_->entries.end() || !it->second.state.sourceRegistered)
        return ChunkResult::fail(ChunkErrorCode::UnknownSource,
                                 "chunk source is not registered", key);
    Impl::Entry& entry = it->second;
    if (entry.state.currentRevision ==
        std::numeric_limits<std::uint64_t>::max())
        return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                 "chunk revision counter overflow", key,
                                 entry.state.currentRevision);
    entry.state.currentRevision += 1u;
    entry.state.dirty = true;
    if (!entry.activeSave && !entry.queuedSave)
        entry.state.saveState = ChunkSaveState::Dirty;
    else if (entry.queuedSave)
        entry.state.queuedSaveRevision = entry.state.currentRevision;
    if (outRevision != nullptr) *outRevision = entry.state.currentRevision;
    return ChunkResult::ok();
}

ChunkResult ChunkPager::requestSave(const ChunkKey& key,
                                    ChunkPriority priority,
                                    std::uint64_t* outRequestId) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (!impl_->initialized || impl_->stopping)
        return ChunkResult::fail(ChunkErrorCode::PagerStopped,
                                 "pager is not running", key);
    auto entryIt = impl_->entries.find(key);
    if (entryIt == impl_->entries.end() ||
        !entryIt->second.state.sourceRegistered ||
        !entryIt->second.source)
        return ChunkResult::fail(ChunkErrorCode::UnknownSource,
                                 "chunk source is not registered", key);
    Impl::Entry& entry = entryIt->second;
    ++impl_->diag.savesRequested;
    const auto addTicketTo = [&](const std::shared_ptr<Impl::SaveJob>& job) {
        const std::uint64_t ticket = impl_->nextTicketLocked();
        job->waiters.push_back(ticket);
        impl_->tickets.emplace(ticket, Impl::Ticket{true, key});
        if (outRequestId != nullptr) *outRequestId = ticket;
    };
    const auto activeIt = impl_->activeSaves.find(key);
    if (activeIt != impl_->activeSaves.end() &&
        activeIt->second) {
        const std::shared_ptr<Impl::SaveJob>& active = activeIt->second;
        if (entry.state.currentRevision <= active->revision) {
            addTicketTo(active);
            ++impl_->diag.savesCoalesced;
            return ChunkResult::ok();
        }
        auto queuedIt = impl_->queuedSaves.find(key);
        if (queuedIt != impl_->queuedSaves.end() && queuedIt->second) {
            impl_->diag.savesCoalesced++;
            const std::shared_ptr<Impl::SaveJob>& queued = queuedIt->second;
            addTicketTo(queued);
            if (static_cast<std::uint8_t>(priority) >
                static_cast<std::uint8_t>(queued->priority))
                queued->priority = priority;
            entry.state.queuedSavePriority = queued->priority;
            entry.state.queuedSaveRevision = entry.state.currentRevision;
            return ChunkResult::ok();
        }
        if (impl_->queuedSaves.size() >=
            impl_->config.maxQueuedSaveRequests) {
            ++impl_->diag.savesQueueFullRejections;
            return ChunkResult::fail(ChunkErrorCode::QueueFull,
                                     "save request queue is full", key);
        }
        auto job = std::make_shared<Impl::SaveJob>();
        job->key = key;
        job->priority = priority;
        job->sequence = impl_->nextSequenceLocked();
        job->source = entry.source;
        impl_->enqueueQueuedSaveLocked(job);
        addTicketTo(job);
        entry.state.queuedSaveRevision = entry.state.currentRevision;
        entry.state.queuedSavePriority = priority;
        entry.state.saveState = ChunkSaveState::Saving;
        impl_->cv.notify_all();
        return ChunkResult::ok();
    }
    auto queuedIt = impl_->queuedSaves.find(key);
    if (queuedIt != impl_->queuedSaves.end() && queuedIt->second) {
        const std::shared_ptr<Impl::SaveJob>& queued = queuedIt->second;
        addTicketTo(queued);
        ++impl_->diag.savesCoalesced;
        if (static_cast<std::uint8_t>(priority) >
            static_cast<std::uint8_t>(queued->priority))
            queued->priority = priority;
        entry.state.queuedSavePriority = queued->priority;
        entry.state.queuedSaveRevision = entry.state.currentRevision;
        return ChunkResult::ok();
    }
    if (impl_->queuedSaves.size() >= impl_->config.maxQueuedSaveRequests) {
        ++impl_->diag.savesQueueFullRejections;
        return ChunkResult::fail(ChunkErrorCode::QueueFull,
                                 "save request queue is full", key);
    }
    auto job = std::make_shared<Impl::SaveJob>();
    job->key = key;
    job->priority = priority;
    job->sequence = impl_->nextSequenceLocked();
    job->source = entry.source;
    impl_->enqueueQueuedSaveLocked(job);
    addTicketTo(job);
    entry.state.queuedSaveRevision = entry.state.currentRevision;
    entry.state.queuedSavePriority = priority;
    entry.state.saveState = ChunkSaveState::Queued;
    impl_->cv.notify_all();
    return ChunkResult::ok();
}

ChunkResult ChunkPager::requestLoad(const ChunkKey& key,
                                    ChunkPriority priority,
                                    std::uint64_t* outRequestId) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    if (!impl_->initialized || impl_->stopping)
        return ChunkResult::fail(ChunkErrorCode::PagerStopped,
                                 "pager is not running", key);
    ChunkError keyError = impl_->store->validateKey(key);
    if (!keyError.ok()) return ChunkResult::fail(keyError);
    auto entryIt = impl_->entries.find(key);
    if (entryIt == impl_->entries.end()) {
        Impl::Entry entry;
        entry.state.key = key;
        entry.state.currentRevision = 0;
        entry.state.persistedRevision = 0;
        entry.state.saveState = ChunkSaveState::Clean;
        entry.state.dirty = false;
        entry.state.loadState = ChunkLoadState::Idle;
        entryIt = impl_->entries.emplace(key, std::move(entry)).first;
    }
    Impl::Entry& entry = entryIt->second;
    ++impl_->diag.loadsRequested;
    const auto addTicketTo = [&](const std::shared_ptr<Impl::LoadJob>& job) {
        const std::uint64_t ticket = impl_->nextTicketLocked();
        job->waiters.push_back(ticket);
        impl_->tickets.emplace(ticket, Impl::Ticket{false, key});
        if (outRequestId != nullptr) *outRequestId = ticket;
    };
    auto activeIt = impl_->activeLoads.find(key);
    if (activeIt != impl_->activeLoads.end() && activeIt->second) {
        addTicketTo(activeIt->second);
        ++impl_->diag.loadsCoalesced;
        return ChunkResult::ok();
    }
    auto queuedIt = impl_->queuedLoads.find(key);
    if (queuedIt != impl_->queuedLoads.end() && queuedIt->second) {
        const std::shared_ptr<Impl::LoadJob>& queued = queuedIt->second;
        addTicketTo(queued);
        ++impl_->diag.loadsCoalesced;
        if (static_cast<std::uint8_t>(priority) >
            static_cast<std::uint8_t>(queued->priority))
            queued->priority = priority;
        entry.state.queuedLoadPriority =
            static_cast<std::uint64_t>(queued->priority);
        return ChunkResult::ok();
    }
    if (impl_->queuedLoads.size() >= impl_->config.maxQueuedLoadRequests) {
        ++impl_->diag.loadsQueueFullRejections;
        return ChunkResult::fail(ChunkErrorCode::QueueFull,
                                 "load request queue is full", key);
    }
    auto job = std::make_shared<Impl::LoadJob>();
    job->key = key;
    job->priority = priority;
    job->sequence = impl_->nextSequenceLocked();
    impl_->enqueueQueuedLoadLocked(job);
    addTicketTo(job);
    entry.state.queuedLoadPriority = static_cast<std::uint64_t>(priority);
    entry.state.loadState = ChunkLoadState::Queued;
    impl_->cv.notify_all();
    return ChunkResult::ok();
}

ChunkResult ChunkPager::cancelRequest(std::uint64_t requestId) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto ticketIt = impl_->tickets.find(requestId);
    if (ticketIt == impl_->tickets.end())
        return ChunkResult::fail(ChunkErrorCode::InvalidArgument,
                                 "unknown or completed request ticket");
    const Impl::Ticket ticket = ticketIt->second;
    auto entryIt = impl_->entries.find(ticket.key);
    if (entryIt == impl_->entries.end())
        return ChunkResult::fail(ChunkErrorCode::InvalidArgument,
                                 "request ledger entry missing", ticket.key);
    Impl::Entry& entry = entryIt->second;
    if (ticket.isSave) {
        std::shared_ptr<Impl::SaveJob> job;
        bool active = false;
        const auto activeIt = impl_->activeSaves.find(ticket.key);
        if (activeIt != impl_->activeSaves.end() && activeIt->second &&
            std::find(activeIt->second->waiters.begin(),
                      activeIt->second->waiters.end(),
                      requestId) != activeIt->second->waiters.end()) {
            job = activeIt->second;
            active = true;
        } else {
            const auto queuedIt = impl_->queuedSaves.find(ticket.key);
            if (queuedIt != impl_->queuedSaves.end() && queuedIt->second)
                job = queuedIt->second;
        }
        if (!job)
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "save request is no longer pending",
                                     ticket.key);
        job->waiters.erase(
            std::remove(job->waiters.begin(), job->waiters.end(), requestId),
            job->waiters.end());
        impl_->tickets.erase(ticketIt);
        if (job->waiters.empty()) {
            job->cancel.store(true, std::memory_order_relaxed);
            if (!active && entry.queuedSave == job) {
                impl_->queuedSaves.erase(ticket.key);
                impl_->cancelQueuedLocked(job, entry);
            }
            impl_->cv.notify_all();
        }
        return ChunkResult::ok();
    }
    std::shared_ptr<Impl::LoadJob> job;
    bool active = false;
    const auto activeIt = impl_->activeLoads.find(ticket.key);
    if (activeIt != impl_->activeLoads.end() && activeIt->second &&
        std::find(activeIt->second->waiters.begin(),
                  activeIt->second->waiters.end(),
                  requestId) != activeIt->second->waiters.end()) {
        job = activeIt->second;
        active = true;
    } else {
        const auto queuedIt = impl_->queuedLoads.find(ticket.key);
        if (queuedIt != impl_->queuedLoads.end() && queuedIt->second)
            job = queuedIt->second;
    }
    if (!job)
        return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                 "load request is no longer pending",
                                 ticket.key);
    job->waiters.erase(
        std::remove(job->waiters.begin(), job->waiters.end(), requestId),
        job->waiters.end());
    impl_->tickets.erase(ticketIt);
    if (job->waiters.empty()) {
        job->cancel.store(true, std::memory_order_relaxed);
        if (!active && entry.queuedLoad == job) {
            impl_->queuedLoads.erase(ticket.key);
            impl_->cancelQueuedLoadLocked(job, entry);
        }
        impl_->cv.notify_all();
    }
    return ChunkResult::ok();
}

ChunkResult ChunkPager::queryLedger(const ChunkKey& key,
                                    ChunkLedgerState& out) const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    const auto it = impl_->entries.find(key);
    if (it == impl_->entries.end())
        return ChunkResult::fail(ChunkErrorCode::UnknownSource,
                                 "no ledger entry for chunk key", key);
    out = it->second.state;
    return ChunkResult::ok();
}

std::uint64_t ChunkPager::persistedRevision(const ChunkKey& key) const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    const auto it = impl_->entries.find(key);
    return it == impl_->entries.end() ? 0u : it->second.state.persistedRevision;
}

std::uint64_t ChunkPager::currentRevision(const ChunkKey& key) const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    const auto it = impl_->entries.find(key);
    return it == impl_->entries.end() ? 0u : it->second.state.currentRevision;
}

std::vector<ChunkSaveCompletion> ChunkPager::pollSaveCompletions(
    std::size_t maxCount) {
    std::vector<ChunkSaveCompletion> result;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    while (!impl_->pendingSaveNotices.empty() && result.size() < maxCount) {
        result.push_back(std::move(impl_->pendingSaveNotices.front()));
        impl_->pendingSaveNotices.pop_front();
    }
    if (!result.empty()) impl_->cv.notify_all();
    return result;
}

std::vector<ChunkLoadCompletion> ChunkPager::pollLoadCompletions(
    std::size_t maxCount) {
    std::vector<ChunkLoadCompletion> result;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    while (!impl_->pendingLoadNotices.empty() && result.size() < maxCount) {
        Impl::PendingLoad pending =
            std::move(impl_->pendingLoadNotices.front());
        impl_->pendingLoadNotices.pop_front();
        impl_->loadReservedBytes =
            Impl::saturatingSub(impl_->loadReservedBytes, pending.reservedBytes);
        impl_->decodedStagingBytes =
            Impl::saturatingSub(impl_->decodedStagingBytes, pending.stagingBytes);
        result.push_back(std::move(pending.completion));
    }
    if (!result.empty()) {
        impl_->updatePeaksLocked();
        impl_->cv.notify_all();
    }
    return result;
}

ChunkPagerDiagnostics ChunkPager::diagnostics() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    ChunkPagerDiagnostics snapshot = impl_->diag;
    snapshot.saveWorkers = impl_->config.saveWorkers;
    snapshot.loadWorkers = impl_->config.loadWorkers;
    snapshot.queuedSaveJobs =
        static_cast<std::uint32_t>(impl_->queuedSaves.size());
    snapshot.queuedLoadJobs =
        static_cast<std::uint32_t>(impl_->queuedLoads.size());
    snapshot.activeSaveJobs =
        static_cast<std::uint32_t>(impl_->activeSaves.size());
    snapshot.activeLoadJobs =
        static_cast<std::uint32_t>(impl_->activeLoads.size());
    snapshot.pendingSaveNotices =
        static_cast<std::uint32_t>(impl_->pendingSaveNotices.size());
    snapshot.pendingLoadNotices =
        static_cast<std::uint32_t>(impl_->pendingLoadNotices.size());
    snapshot.saveReservedBytes = impl_->saveReservedBytes;
    snapshot.loadReservedBytes = impl_->loadReservedBytes;
    snapshot.saveSnapshotBytes = impl_->saveSnapshotBytes;
    snapshot.saveStoredBytes = impl_->saveStoredBytes;
    snapshot.loadStoredBytes = impl_->loadStoredBytes;
    snapshot.decodedStagingBytes = impl_->decodedStagingBytes;
    snapshot.compressionBufferBytes = impl_->compressionBufferBytes;
    snapshot.openFiles = impl_->openFiles;
    snapshot.peakSaveReservedBytes =
        std::max(snapshot.peakSaveReservedBytes, snapshot.saveReservedBytes);
    snapshot.peakLoadReservedBytes =
        std::max(snapshot.peakLoadReservedBytes, snapshot.loadReservedBytes);
    snapshot.peakSaveSnapshotBytes =
        std::max(snapshot.peakSaveSnapshotBytes, snapshot.saveSnapshotBytes);
    snapshot.peakSaveStoredBytes =
        std::max(snapshot.peakSaveStoredBytes, snapshot.saveStoredBytes);
    snapshot.peakLoadStoredBytes =
        std::max(snapshot.peakLoadStoredBytes, snapshot.loadStoredBytes);
    snapshot.peakDecodedStagingBytes =
        std::max(snapshot.peakDecodedStagingBytes,
                 snapshot.decodedStagingBytes);
    snapshot.peakCompressionBufferBytes =
        std::max(snapshot.peakCompressionBufferBytes,
                 snapshot.compressionBufferBytes);
    snapshot.peakOpenFiles =
        std::max(snapshot.peakOpenFiles, snapshot.openFiles);
    snapshot.peakActiveSaveJobs = std::max<std::uint32_t>(
        snapshot.peakActiveSaveJobs, snapshot.activeSaveJobs);
    snapshot.peakActiveLoadJobs = std::max<std::uint32_t>(
        snapshot.peakActiveLoadJobs, snapshot.activeLoadJobs);
    snapshot.scratchReservedBytes =
        impl_->saveReservedBytes + impl_->loadReservedBytes;
    return snapshot;
}

void ChunkPager::stop() {
    std::vector<std::thread> saveToJoin;
    std::vector<std::thread> loadToJoin;
    {
        std::unique_lock<std::mutex> lock(impl_->mutex);
        if (impl_->everStopped && !impl_->initialized) return;
        impl_->stopping = true;
        // Cancel queued save descriptors.
        while (!impl_->queuedSaves.empty()) {
            auto it = impl_->queuedSaves.begin();
            const std::shared_ptr<Impl::SaveJob> job = it->second;
            impl_->queuedSaves.erase(it);
            const auto entryIt = impl_->entries.find(job->key);
            if (entryIt != impl_->entries.end())
                impl_->cancelQueuedLocked(job, entryIt->second);
            else
                job->cancel.store(true, std::memory_order_relaxed);
        }
        while (!impl_->queuedLoads.empty()) {
            auto it = impl_->queuedLoads.begin();
            const std::shared_ptr<Impl::LoadJob> job = it->second;
            impl_->queuedLoads.erase(it);
            const auto entryIt = impl_->entries.find(job->key);
            if (entryIt != impl_->entries.end())
                impl_->cancelQueuedLoadLocked(job, entryIt->second);
            else
                job->cancel.store(true, std::memory_order_relaxed);
        }
        impl_->tickets.clear();
        for (auto& [key, job] : impl_->activeSaves) {
            (void)key;
            job->cancel.store(true, std::memory_order_relaxed);
        }
        for (auto& [key, job] : impl_->activeLoads) {
            (void)key;
            job->cancel.store(true, std::memory_order_relaxed);
        }
        // Discard undrained completion handoffs and release their staging.
        while (!impl_->pendingLoadNotices.empty()) {
            Impl::PendingLoad pending =
                std::move(impl_->pendingLoadNotices.front());
            impl_->pendingLoadNotices.pop_front();
            impl_->loadReservedBytes = Impl::saturatingSub(
                impl_->loadReservedBytes, pending.reservedBytes);
            impl_->decodedStagingBytes = Impl::saturatingSub(
                impl_->decodedStagingBytes, pending.stagingBytes);
        }
        impl_->pendingSaveNotices.clear();
        impl_->cv.notify_all();
        saveToJoin.swap(impl_->saveThreads);
        loadToJoin.swap(impl_->loadThreads);
    }
    for (std::thread& thread : saveToJoin) {
        if (thread.joinable()) thread.join();
    }
    for (std::thread& thread : loadToJoin) {
        if (thread.joinable()) thread.join();
    }
    std::lock_guard<std::mutex> lock(impl_->mutex);
    for (auto& [key, entry] : impl_->entries) {
        (void)key;
        entry.source.reset();
        entry.activeSave.reset();
        entry.queuedSave.reset();
        entry.activeLoad.reset();
        entry.queuedLoad.reset();
    }
    // Active job completions release their reservations in finalize; anything
    // left here is defensive cleanup after joins.
    impl_->tickets.clear();
    while (!impl_->pendingSaveNotices.empty())
        impl_->pendingSaveNotices.pop_front();
    while (!impl_->pendingLoadNotices.empty()) {
        Impl::PendingLoad pending =
            std::move(impl_->pendingLoadNotices.front());
        impl_->pendingLoadNotices.pop_front();
        impl_->loadReservedBytes =
            Impl::saturatingSub(impl_->loadReservedBytes, pending.reservedBytes);
        impl_->decodedStagingBytes =
            Impl::saturatingSub(impl_->decodedStagingBytes, pending.stagingBytes);
    }
    impl_->initialized = false;
    impl_->everStopped = true;
    impl_->updatePeaksLocked();
    impl_->cv.notify_all();
}

bool ChunkPager::running() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->initialized && !impl_->stopping;
}
