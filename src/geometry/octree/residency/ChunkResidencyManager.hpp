#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "src/core/memory/MemoryRegionId.hpp"
#include "src/geometry/octree/residency/ChunkExternalConsumerGate.hpp"
#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/geometry/octree/residency/ChunkLifecycleEvent.hpp"
#include "src/geometry/octree/residency/ChunkLifecycleListener.hpp"
#include "src/geometry/octree/residency/ChunkPageOutPhase.hpp"
#include "src/geometry/octree/residency/ChunkPager.hpp"
#include "src/geometry/octree/residency/ChunkQuiescenceRequest.hpp"
#include "src/geometry/octree/residency/ChunkResidencyConfig.hpp"
#include "src/geometry/octree/residency/ChunkResidencyDiagnostics.hpp"
#include "src/geometry/octree/residency/ChunkResidencyRecord.hpp"
#include "src/geometry/octree/residency/ChunkResult.hpp"
#include "src/geometry/octree/residency/ChunkStore.hpp"

class MemoryBudgetController;
class Octree;
class ChunkResidencyPin;
class ChunkResidencyLease;

// Persistence-aware chunk residency manager (Phase 4, CPU only, Vulkan-free).
// Owns/coordinates one ChunkPager plus a per-chunk residency/durability ledger
// and Task 27 region/scratch accounting. It never detaches a subtree unless
// durability/revision/access guards AND an explicit external-consumer gate
// approve; no production GPU gate exists in this phase, so production page-out
// is refused until Phase 5 supplies one.
//
// Lock order (outermost -> innermost):
//   Octree::treeMutex -> manager metadata mutex -> ChunkPager mutex /
//   MemoryRegionResidency mutex / MemoryBudgetController mutex
// The manager NEVER acquires Octree::treeMutex while holding its metadata
// mutex. Callbacks/listeners are invoked outside manager metadata and tree
// locks.
class ChunkResidencyManager {
public:
    explicit ChunkResidencyManager(std::shared_ptr<ChunkStore> store,
                                   MemoryBudgetController* controller = nullptr,
                                   const ChunkResidencyConfig& config = {});
    ~ChunkResidencyManager();
    ChunkResidencyManager(const ChunkResidencyManager&) = delete;
    ChunkResidencyManager& operator=(const ChunkResidencyManager&) = delete;

    bool enabled() const { return store_ != nullptr && config_.enabled; }
    bool initialized() const;
    bool running() const;

    ChunkResult init();
    void shutdown();

    void setMemoryBudgetController(MemoryBudgetController* controller);
    MemoryBudgetController* memoryBudgetController() const {
        return controller_;
    }
    void setExternalConsumerGate(ChunkExternalConsumerGate* gate);
    ChunkExternalConsumerGate* externalConsumerGate() const { return gate_; }
    void addListener(ChunkLifecycleListener* listener);
    void removeListener(ChunkLifecycleListener* listener);

    const ChunkStore& store() const { return *store_; }
    ChunkStore& store() { return *store_; }
    ChunkPager& pager() { return *pager_; }
    const ChunkPager& pager() const { return *pager_; }

    // Registers one live (Resident) or persisted-but-absent (PagedOut) chunk.
    // The key must match the store manifest and world/layer identity; only
    // exact octree chunks are supported for live residency.
    ChunkResult registerChunk(const ChunkKey& key,
                              std::shared_ptr<Octree> tree);
    ChunkResult unregisterChunk(const ChunkKey& key);
    void unregisterTree(const Octree& tree);

    ChunkResult requestSave(const ChunkKey& key,
                            ChunkPriority priority = ChunkPriority::Normal,
                            std::uint64_t* outRequestId = nullptr);
    ChunkResult markDirty(const ChunkKey& key,
                          std::uint64_t* outRevision = nullptr);

    ChunkResult requestPageIn(
        const ChunkKey& key, ChunkPriority priority = ChunkPriority::Normal,
        std::uint64_t* outTicket = nullptr);
    ChunkResult cancelLoadRequest(std::uint64_t ticket);

    bool tryAcquirePin(const ChunkKey& key, ChunkResidencyPin& out);
    bool tryAcquireLease(const ChunkKey& key, ChunkResidencyLease& out);
    bool tryAcquireReaderGuard(const ChunkKey& key, ChunkResidencyLease& out);

    // Explicit synchronous page-out convenience for immediate gates: starts a
    // request and processes it once. A gate returning Pending leaves the
    // request reserved and returns ChunkErrorCode::Deferred; callers that need
    // asynchronous progress use requestPageOut/processPageOutRequests.
    ChunkResult pageOut(const ChunkKey& key,
                        ChunkPageOutRefusalReason* outReason = nullptr);

    // Phase 5 non-blocking page-out lifecycle. requestPageOut reserves
    // Unloading/Preparing, emits PageOutRequested once, validates the persisted
    // header outside manager locks and calls gate->beginPageOut without
    // blocking. processPageOutRequests polls pending tickets and performs
    // bounded revalidation + transactional detach when Ready. Cancellation
    // invokes the provider outside locks and restores Resident when the chunk
    // still belongs to the same generation.
    ChunkResult requestPageOut(const ChunkKey& key,
                               std::uint64_t* outRequestId = nullptr);
    ChunkResult processPageOutRequests(std::size_t maxCount = 16);
    ChunkResult cancelPageOutRequest(
        std::uint64_t requestId,
        ChunkPageOutRefusalReason reason =
            ChunkPageOutRefusalReason::PageOutCancelled,
        const char* message = "page-out cancelled");
    ChunkResult cancelAllPageOut(
        ChunkPageOutRefusalReason reason =
            ChunkPageOutRefusalReason::PageOutCancelled,
        const char* message = "all page-out requests cancelled");

    ChunkResult processCompletions(
        std::size_t maxCount = static_cast<std::size_t>(-1));
    // Explicit bounded maintenance: polls completions, pressure-aware saving,
    // eligible page-out selection and deferred page-in resumption. Never does
    // synchronous disk IO or frame-critical tree scans.
    ChunkResult maintenance();

    void touch(const ChunkKey& key, float cameraDistance = -1.0f);
    ChunkResult syncLedger(const ChunkKey& key);

    bool record(const ChunkKey& key, ChunkResidencyRecord& out) const;
    std::vector<ChunkResidencyRecord> records() const;
    ChunkResidencyDiagnostics diagnostics() const;

    // Stable chunk-derived MemoryRegionId; registration rejects any collision
    // between distinct keys instead of silently merging them.
    static MemoryRegionId regionIdForKey(const ChunkKey& key);

private:
    friend class ChunkResidencyPin;
    friend class ChunkResidencyLease;
    struct Entry {
        ChunkResidencyRecord record;
        bool sourceRegistered = false;
        bool regionRegistered = false;
        bool saveTicketPending = false;
    };
    struct LoadTicketInfo {
        ChunkKey key;
    };
    struct PendingPageOut {
        std::uint64_t requestId = 0;
        ChunkKey key;
        std::shared_ptr<Octree> tree;
        glm::vec3 cubeMin{0.0f};
        float cubeLength = 0.0f;
        std::uint64_t expectedGeneration = 0;
        std::uint64_t expectedTreeGeneration = 0;
        std::uint64_t gateTicket = 0;
        ChunkPageOutPhase phase = ChunkPageOutPhase::Preparing;
        std::uint64_t createdTick = 0;
        std::uint64_t lastPollTick = 0;
        ChunkPageOutRefusalReason lastReason =
            ChunkPageOutRefusalReason::None;
        std::string lastMessage;
        bool gateStarted = false;
        bool detachInProgress = false;
        bool maintenanceRequested = false;
    };
    struct CallbackToken {
        std::atomic<bool> alive{true};
    };

    mutable std::mutex mutex_;
    ChunkResidencyConfig config_;
    std::shared_ptr<ChunkStore> store_;
    std::unique_ptr<ChunkPager> pager_;
    MemoryBudgetController* controller_ = nullptr;
    ChunkExternalConsumerGate* gate_ = nullptr;
    std::vector<ChunkLifecycleListener*> listeners_;
    std::unordered_map<ChunkKey, Entry, ChunkKey::Hash> entries_;
    std::unordered_map<MemoryRegionId, ChunkKey> regionKeys_;
    std::unordered_map<const Octree*, std::uint32_t> treeChunkCounts_;
    std::unordered_map<std::uint64_t, LoadTicketInfo> loadTickets_;
    std::unordered_map<std::uint64_t, PendingPageOut> pendingPageOuts_;
    std::unordered_map<ChunkKey, std::uint64_t, ChunkKey::Hash>
        pendingPageOutByKey_;
    std::shared_ptr<CallbackToken> callbackToken_;
    std::uint64_t nextManagerTicket_ = 1;
    std::uint64_t tick_ = 0;
    bool initialized_ = false;
    bool shuttingDown_ = false;

    std::uint64_t revisionMismatches_ = 0;
    std::uint64_t pageOutAttempts_ = 0;
    std::uint64_t pageOutSuccesses_ = 0;
    std::uint64_t pendingPageOutAborts_ = 0;
    std::uint64_t pendingPageOutResetCancellations_ = 0;
    std::uint64_t pendingPageOutShutdownCancellations_ = 0;
    std::uint64_t pendingPageOutUnregisterCancellations_ = 0;
    std::uint64_t pendingPageOutGatePolls_ = 0;
    std::array<std::atomic<std::uint64_t>,
               static_cast<std::size_t>(ChunkPageOutRefusalReason::Count)>
        pageOutRefusals_{};
    std::uint64_t pageInRequests_ = 0;
    std::uint64_t pageInCoalesced_ = 0;
    std::uint64_t pageInSuccesses_ = 0;
    std::uint64_t pageInFailures_ = 0;
    std::uint64_t pageInCancelled_ = 0;
    std::uint64_t pageInSuppressed_ = 0;
    std::uint64_t savesRequested_ = 0;
    std::uint64_t savesCompleted_ = 0;
    std::uint64_t savesFailed_ = 0;
    std::uint64_t savesStale_ = 0;
    std::uint64_t lastLogicalBytesRemoved_ = 0;
    std::uint64_t totalLogicalBytesRemoved_ = 0;
    std::uint64_t totalAllocatorBytesReleased_ = 0;
    std::uint64_t totalPayloadBytesReleased_ = 0;
    std::uint64_t failedFiles_ = 0;
    std::uint64_t missingFiles_ = 0;
    std::uint64_t corruptFiles_ = 0;
    std::uint64_t maintenanceRuns_ = 0;
    std::uint64_t maintenanceSavesRequested_ = 0;
    std::uint64_t maintenancePageOuts_ = 0;
    std::uint64_t maintenanceDeferredLoads_ = 0;
    std::uint64_t treeLockWaitNs_ = 0;
    std::uint64_t treeLockHoldNs_ = 0;
    std::uint64_t totalAttachNs_ = 0;
    std::uint64_t totalDetachNs_ = 0;

    void releasePin(const ChunkKey& key) noexcept;
    void releaseLease(const ChunkKey& key, bool reader) noexcept;
    void publishEvent(const ChunkLifecycleEvent& event) const;
    void onTreeMutation(const Octree& tree,
                        const std::vector<BoundingCube>& cubes);
    void onTreeReset(const Octree& tree);
    void refreshRegionLocked(const Entry& entry);
    void updateLedgerLocked(Entry& entry, const ChunkLedgerState& ledger);
    bool refusal(ChunkPageOutRefusalReason reason, const ChunkKey& key,
                 ChunkPageOutRefusalReason* outReason, const char* message);
    void unregisterTreeInternal(const Octree* tree, bool notify);
    void fillPendingRecordLocked(Entry& entry) const;
    bool validatePersistedHeaderOutsideLocks(
        const ChunkKey& key, std::uint64_t expectedRevision,
        ChunkPageOutRefusalReason* outReason, std::string* outMessage) const;
    void abortPendingPageOut(std::uint64_t requestId,
                             ChunkPageOutRefusalReason reason,
                             const std::string& message);
    ChunkResult attemptDetachPending(std::uint64_t requestId);
    void cancelPendingForTreeBeforeRemoval(
        const Octree* tree, ChunkPageOutRefusalReason reason,
        std::uint64_t* outCount = nullptr);
    bool transitionsBlocked(std::string* reason,
                            ChunkPageOutRefusalReason* outRefusal = nullptr) const;
};
