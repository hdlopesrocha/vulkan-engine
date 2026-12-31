#include "src/geometry/octree/residency/ChunkResidencyManager.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <exception>
#include <limits>
#include <unordered_set>

#include "src/core/memory/MemoryAccountingSnapshot.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/core/memory/MemoryRegionResidency.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/residency/ChunkOctreeAttachment.hpp"
#include "src/geometry/octree/residency/ChunkResidencyLease.hpp"
#include "src/geometry/octree/residency/ChunkResidencyPin.hpp"
#include "src/geometry/octree/residency/ChunkSnapshotBuilder.hpp"

namespace {

bool cubeInsideChunk(const BoundingCube& changed, const glm::vec3& chunkMin,
                     float chunkLength) {
    const glm::vec3 cMin = changed.getMin();
    const float cLen = changed.getLengthX();
    const float eps = 1e-5f * std::max(1.0f, chunkLength);
    return cMin.x >= chunkMin.x - eps && cMin.y >= chunkMin.y - eps &&
           cMin.z >= chunkMin.z - eps &&
           cMin.x + cLen <= chunkMin.x + chunkLength + eps &&
           cMin.y + cLen <= chunkMin.y + chunkLength + eps &&
           cMin.z + cLen <= chunkMin.z + chunkLength + eps;
}

ChunkRepresentationKind representationFor(ChunkPayloadKind kind) {
    switch (kind) {
        case ChunkPayloadKind::OctreeGzip:
            return ChunkRepresentationKind::ExactOctree;
        case ChunkPayloadKind::SdfCmp01Native:
            return ChunkRepresentationKind::NativeCompressed;
    }
    return ChunkRepresentationKind::Unknown;
}

bool exactOctreeKind(ChunkPayloadKind kind) {
    return kind == ChunkPayloadKind::OctreeGzip;
}

MemoryRegionResidency::RegionState mapRegionState(ChunkResidencyState state) {
    switch (state) {
        case ChunkResidencyState::Resident:
        case ChunkResidencyState::Unloading:
            return MemoryRegionResidency::RegionState::Resident;
        case ChunkResidencyState::Loading:
            return MemoryRegionResidency::RegionState::Loading;
        case ChunkResidencyState::PagedOut:
            return MemoryRegionResidency::RegionState::Evicted;
        case ChunkResidencyState::Failed:
            return MemoryRegionResidency::RegionState::Failed;
    }
    return MemoryRegionResidency::RegionState::Unloaded;
}

std::uint64_t mix64(std::uint64_t value) {
    value += 0x9e3779b97f4a7c15ull;
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebull;
    return value ^ (value >> 31);
}

} // namespace

ChunkResidencyManager::ChunkResidencyManager(
    std::shared_ptr<ChunkStore> store, MemoryBudgetController* controller,
    const ChunkResidencyConfig& config)
    : config_(config),
      store_(store != nullptr ? std::move(store) : config.store),
      controller_(controller),
      callbackToken_(std::make_shared<CallbackToken>()) {
    for (auto& counter : pageOutRefusals_)
        counter.store(0u, std::memory_order_relaxed);
    if (store_ != nullptr) {
        pager_ = std::make_unique<ChunkPager>(store_, config_.pager);
        if (controller_ != nullptr) {
            pager_->setMemoryAccount(controller_, MemorySubsystem::Streaming,
                                     kMemoryRegionGlobal);
        }
    }
}

ChunkResidencyManager::~ChunkResidencyManager() { shutdown(); }

bool ChunkResidencyManager::initialized() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return initialized_ && !shuttingDown_;
}

bool ChunkResidencyManager::running() const {
    return initialized() && pager_ != nullptr && pager_->running();
}

ChunkResult ChunkResidencyManager::init() {
    if (!enabled() || pager_ == nullptr) {
        return ChunkResult::fail(
            ChunkErrorCode::UnsupportedOperation,
            "chunk residency is disabled or has no chunk store");
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (shuttingDown_) {
            return ChunkResult::fail(ChunkErrorCode::PagerStopped,
                                     "chunk residency manager is shut down");
        }
        if (initialized_) {
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk residency manager already initialized");
        }
    }
    ChunkResult result = pager_->init();
    if (!result.success) return result;
    std::lock_guard<std::mutex> lock(mutex_);
    initialized_ = true;
    return ChunkResult::ok();
}

void ChunkResidencyManager::shutdown() {
    std::vector<std::shared_ptr<Octree>> trees;
    std::vector<MemoryRegionId> regions;
    struct CancelInfo {
        std::uint64_t ticket = 0;
        ChunkQuiescenceRequest request;
        bool started = false;
    };
    std::vector<CancelInfo> cancellations;
    ChunkExternalConsumerGate* gate = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (shuttingDown_) return;
        shuttingDown_ = true;
        if (callbackToken_) callbackToken_->alive.store(false);
        trees.reserve(entries_.size());
        for (const auto& [key, entry] : entries_) {
            (void)key;
            if (entry.record.tree &&
                std::find(trees.begin(), trees.end(), entry.record.tree) ==
                    trees.end()) {
                trees.push_back(entry.record.tree);
            }
            if (entry.regionRegistered)
                regions.push_back(regionIdForKey(entry.record.key));
        }
        gate = gate_;
        cancellations.reserve(pendingPageOuts_.size());
        for (const auto& [id, pending] : pendingPageOuts_) {
            (void)id;
            CancelInfo info;
            info.ticket = pending.gateTicket;
            info.started = pending.gateStarted;
            info.request.requestId = pending.requestId;
            info.request.key = pending.key;
            info.request.generation = pending.expectedGeneration;
            info.request.treeGeneration = pending.expectedTreeGeneration;
            cancellations.push_back(info);
            ++pendingPageOutShutdownCancellations_;
        }
        pendingPageOuts_.clear();
        pendingPageOutByKey_.clear();
    }
    if (gate != nullptr) {
        for (const CancelInfo& info : cancellations) {
            if (!info.started) continue;
            try {
                gate->cancelPageOut(info.ticket, info.request);
            } catch (...) {
            }
        }
    }
    if (pager_ != nullptr) pager_->stop();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (controller_ != nullptr && config_.registerRegionsWithMemoryController) {
            for (MemoryRegionId id : regions)
                controller_->regionResidency().eraseRegion(id);
        }
        entries_.clear();
        regionKeys_.clear();
        loadTickets_.clear();
        treeChunkCounts_.clear();
        pendingPageOuts_.clear();
        pendingPageOutByKey_.clear();
        initialized_ = false;
    }
    for (const auto& tree : trees) {
        if (tree) {
            tree->setMutationCallback({});
            tree->setResetCallback({});
            tree->releaseResidencyOwner(this);
        }
    }
}

void ChunkResidencyManager::setMemoryBudgetController(
    MemoryBudgetController* controller) {
    std::lock_guard<std::mutex> lock(mutex_);
    controller_ = controller;
    if (pager_ != nullptr) {
        pager_->setMemoryAccount(controller_, MemorySubsystem::Streaming,
                                 kMemoryRegionGlobal);
    }
}

void ChunkResidencyManager::setExternalConsumerGate(
    ChunkExternalConsumerGate* gate) {
    std::lock_guard<std::mutex> lock(mutex_);
    gate_ = gate;
}

void ChunkResidencyManager::addListener(ChunkLifecycleListener* listener) {
    if (listener == nullptr) return;
    std::lock_guard<std::mutex> lock(mutex_);
    if (std::find(listeners_.begin(), listeners_.end(), listener) ==
        listeners_.end())
        listeners_.push_back(listener);
}

void ChunkResidencyManager::removeListener(ChunkLifecycleListener* listener) {
    std::lock_guard<std::mutex> lock(mutex_);
    listeners_.erase(std::remove(listeners_.begin(), listeners_.end(), listener),
                     listeners_.end());
}

void ChunkResidencyManager::publishEvent(const ChunkLifecycleEvent& event) const {
    std::vector<ChunkLifecycleListener*> listeners;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        listeners = listeners_;
    }
    for (ChunkLifecycleListener* listener : listeners) {
        if (listener != nullptr) listener->onChunkLifecycleEvent(event);
    }
}

MemoryRegionId ChunkResidencyManager::regionIdForKey(const ChunkKey& key) {
    std::uint64_t h = mix64(key.worldIdHash);
    h ^= mix64(static_cast<std::uint64_t>(key.layerId) ^
               (static_cast<std::uint64_t>(key.chunkLevel) << 32));
    h ^= mix64((static_cast<std::uint64_t>(
                    static_cast<std::uint32_t>(key.gridX)) << 32) |
               static_cast<std::uint32_t>(key.gridY));
    h ^= mix64(static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(key.gridZ)));
    return h == kMemoryRegionGlobal ? 1u : h;
}

void ChunkResidencyManager::updateLedgerLocked(Entry& entry,
                                               const ChunkLedgerState& ledger) {
    ChunkResidencyRecord& record = entry.record;
    if (ledger.currentRevision != 0u)
        record.currentRevision = ledger.currentRevision;
    record.persistedRevision =
        std::max(record.persistedRevision, ledger.persistedRevision);
    if (ledger.hasPersistedFile) {
        record.hasPersistedFile = true;
        record.persistedKind = ledger.persistedKind;
        record.persistedPayloadVersion = ledger.persistedPayloadVersion;
        record.fileBytes = ledger.fileBytes;
        record.fileCrc32 = ledger.fileCrc32;
        record.representation = representationFor(ledger.persistedKind);
        record.persistedLosslessExact = exactOctreeKind(ledger.persistedKind);
    }
    record.dirty = record.currentRevision > record.persistedRevision;
    if (ledger.saveState == ChunkSaveState::Saving ||
        ledger.saveState == ChunkSaveState::Queued) {
        record.durability = ChunkDurabilityState::Saving;
        record.saveInFlight = true;
    } else if (record.dirty) {
        record.durability = ChunkDurabilityState::Dirty;
        record.saveInFlight = false;
    } else if (record.persistedRevision > 0u) {
        record.durability = ChunkDurabilityState::CleanPersisted;
        record.saveInFlight = false;
    } else {
        record.durability = ChunkDurabilityState::NeverPersisted;
        record.saveInFlight = false;
    }
    if (record.durability != ChunkDurabilityState::Saving)
        record.saveRequested = false;
}

void ChunkResidencyManager::refreshRegionLocked(const Entry& entry) {
    if (!config_.registerRegionsWithMemoryController || controller_ == nullptr ||
        !entry.regionRegistered)
        return;
    const ChunkResidencyRecord& record = entry.record;
    MemoryRegionResidency::RegionRecord region;
    region.id = regionIdForKey(record.key);
    region.subsystem = MemorySubsystem::Octree;
    region.category = MemoryCategory::AuthoritativeWorld;
    region.state = mapRegionState(record.residency);
    region.bytes = record.residency == ChunkResidencyState::Resident
                       ? record.logicalResidentBytes
                       : 0;
    region.generation = record.generation;
    region.lastUseTick = record.lastUseTick;
    region.pinCount = record.pinCount;
    region.activeUsers = record.activeUsers + record.readerCount;
    region.priority = record.priority;
    region.cameraDistance = record.cameraDistance;
    region.regenerationCost = record.regenerationCost;
    region.authoritative = true;
    region.unsavedChanges = record.dirty || record.durability == ChunkDurabilityState::Saving;
    region.inFlight = record.saveInFlight || record.loadInFlight ||
                      record.pendingDetach || record.pendingAttach ||
                      record.residency == ChunkResidencyState::Unloading ||
                      record.residency == ChunkResidencyState::Loading;
    const float half = record.cubeLength * 0.5f;
    region.minX = record.cubeMin.x;
    region.minZ = record.cubeMin.z;
    region.maxX = record.cubeMin.x + record.cubeLength;
    region.maxZ = record.cubeMin.z + record.cubeLength;
    (void)half;
    region.persisted = record.hasPersistedFile;
    region.durableCurrent = record.persistedLosslessExact &&
                            record.hasPersistedFile &&
                            record.persistedRevision == record.currentRevision &&
                            !record.dirty &&
                            record.durability == ChunkDurabilityState::CleanPersisted;
    region.pagingOut = record.residency == ChunkResidencyState::Unloading;
    region.pagingIn = record.residency == ChunkResidencyState::Loading;
    region.currentRevision = record.currentRevision;
    region.persistedRevision = record.persistedRevision;
    region.persistedFileBytes = record.fileBytes;
    region.persistedFileCrc32 = record.fileCrc32;
    region.durability = static_cast<std::uint8_t>(record.durability);
    controller_->regionResidency().registerRegion(region, true);
    if (record.residency == ChunkResidencyState::Failed) {
        controller_->regionResidency().setState(
            region.id, MemoryRegionResidency::RegionState::Failed);
        controller_->regionResidency().setBytes(region.id, 0);
    } else if (record.residency == ChunkResidencyState::PagedOut) {
        controller_->regionResidency().setState(
            region.id, MemoryRegionResidency::RegionState::Evicted);
        controller_->regionResidency().setBytes(region.id, 0);
    }
    controller_->regionResidency().setPersistence(
        region.id, record.currentRevision, record.persistedRevision,
        record.hasPersistedFile, region.durableCurrent, record.fileBytes,
        record.fileCrc32, static_cast<std::uint8_t>(record.durability));
}

bool ChunkResidencyManager::refusal(ChunkPageOutRefusalReason reason,
                                    const ChunkKey& key,
                                    ChunkPageOutRefusalReason* outReason,
                                    const char* message) {
    if (reason != ChunkPageOutRefusalReason::None) {
        const std::size_t index = static_cast<std::size_t>(reason);
        if (index < pageOutRefusals_.size())
            pageOutRefusals_[index].fetch_add(1u, std::memory_order_relaxed);
    }
    if (outReason != nullptr) *outReason = reason;
    (void)key;
    (void)message;
    return false;
}

ChunkResult ChunkResidencyManager::registerChunk(
    const ChunkKey& key, std::shared_ptr<Octree> tree) {
    if (!enabled() || pager_ == nullptr) {
        return ChunkResult::fail(ChunkErrorCode::UnsupportedOperation,
                                 "chunk residency is disabled", key);
    }
    if (!tree) {
        return ChunkResult::fail(ChunkErrorCode::InvalidArgument,
                                 "chunk registration requires an octree", key);
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!initialized_ || shuttingDown_) {
            return ChunkResult::fail(ChunkErrorCode::PagerStopped,
                                     "chunk residency manager is not running",
                                     key);
        }
    }
    ChunkError keyError = store_->validateKey(key);
    if (!keyError.ok()) return ChunkResult::fail(keyError);
    glm::vec3 cubeMin{0.0f};
    float cubeLength = 0.0f;
    ChunkResult bounds = store_->boundsForKey(key, cubeMin, cubeLength);
    if (!bounds.success) return bounds;

    bool exists = false;
    bool isRoot = false;
    ChunkOctreeAttachment::Measure measure;
    ChunkResult probe = ChunkOctreeAttachment::probe(
        *tree, key, cubeMin, cubeLength, exists, isRoot, measure);
    if (!probe.success && probe.error.code != ChunkErrorCode::ChunkNotFound) {
        return probe;
    }
    if (probe.success) exists = true;
    if (!exists) measure = {};

    const bool hasFile = store_->hasChunkFile(key);
    ChunkFileHeader header;
    bool headerValid = false;
    ChunkResult headerResult;
    if (hasFile) {
        headerResult = store_->readChunkHeader(key, header);
        headerValid = headerResult.success;
    }
    if (!exists && hasFile && !headerValid) {
        return ChunkResult::fail(headerResult.error);
    }
    if (!exists && !hasFile) {
        return ChunkResult::fail(ChunkErrorCode::ChunkNotFound,
                                 "chunk is absent from the tree and no persisted file exists",
                                 key);
    }

    ChunkResidencyRecord record;
    record.key = key;
    record.tree = tree;
    record.cubeMin = cubeMin;
    record.cubeLength = cubeLength;
    record.nodeCount = measure.nodes;
    record.childBlockCount = measure.childBlocks;
    record.logicalResidentBytes = measure.logicalBytes;
    record.generation = 1;
    record.lastUseTick = 0;
    record.cameraDistance = 0.0f;
    record.priority = 0.0f;
    record.regenerationCost = 1.0f;

    ChunkLifecycleEvent event;
    event.kind = ChunkLifecycleEvent::Kind::Registered;
    event.key = key;
    const bool registerRegion =
        config_.registerRegionsWithMemoryController && controller_ != nullptr;
    const MemoryRegionId rid = regionIdForKey(key);

    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (entries_.find(key) != entries_.end()) {
            return ChunkResult::fail(ChunkErrorCode::AlreadyRegistered,
                                     "chunk key is already registered", key);
        }
        const auto collision = regionKeys_.find(rid);
        if (collision != regionKeys_.end() && !(collision->second == key)) {
            return ChunkResult::fail(
                ChunkErrorCode::InternalError,
                "chunk-derived region id collides with another registered key",
                key);
        }
        const bool firstForTree =
            treeChunkCounts_.find(tree.get()) == treeChunkCounts_.end();
        if (firstForTree && !tree->claimResidencyOwner(this)) {
            return ChunkResult::fail(
                ChunkErrorCode::AlreadyRegistered,
                "octree is already owned by another residency manager", key);
        }
        Entry entry;
        entry.record = record;
        if (exists) {
            entry.record.residency = ChunkResidencyState::Resident;
            entry.record.representation = ChunkRepresentationKind::ExactOctree;
            entry.record.persistedLosslessExact = false;
            entry.record.currentRevision = 1;
            entry.record.persistedRevision = 0;
            entry.record.dirty = true;
            entry.record.durability = ChunkDurabilityState::Dirty;
            if (headerValid) {
                entry.record.hasPersistedFile = true;
                entry.record.persistedKind = header.spec().payloadKind;
                entry.record.persistedPayloadVersion =
                    header.spec().payloadVersion;
                entry.record.fileBytes =
                    static_cast<std::uint64_t>(
                        ChunkFileHeader::kFixedHeaderBytes) +
                    header.spec().storedBytes;
                entry.record.fileCrc32 = header.spec().payloadCrc32;
            }
            ChunkSource source = ChunkSource::octree(key, tree, cubeMin,
                                                     cubeLength);
            ChunkResult registered = pager_->registerSource(source);
            if (!registered.success) {
                if (firstForTree) tree->releaseResidencyOwner(this);
                return registered;
            }
            entry.sourceRegistered = true;
        } else {
            entry.record.residency = ChunkResidencyState::PagedOut;
            entry.record.representation =
                representationFor(header.spec().payloadKind);
            entry.record.persistedLosslessExact =
                exactOctreeKind(header.spec().payloadKind);
            entry.record.currentRevision = header.spec().chunkRevision;
            entry.record.persistedRevision = header.spec().chunkRevision;
            entry.record.dirty = false;
            entry.record.durability =
                header.spec().payloadKind == ChunkPayloadKind::OctreeGzip
                    ? ChunkDurabilityState::CleanPersisted
                    : ChunkDurabilityState::Dirty;
            entry.record.hasPersistedFile = true;
            entry.record.persistedKind = header.spec().payloadKind;
            entry.record.persistedPayloadVersion = header.spec().payloadVersion;
            entry.record.fileBytes =
                static_cast<std::uint64_t>(
                    ChunkFileHeader::kFixedHeaderBytes) +
                header.spec().storedBytes;
            entry.record.fileCrc32 = header.spec().payloadCrc32;
            entry.record.generation = 2;
            entry.record.lastUseTick = ++tick_;
        }
        event.revision = entry.record.currentRevision;
        event.persistedRevision = entry.record.persistedRevision;
        event.generation = entry.record.generation;
        if (registerRegion) {
            entry.regionRegistered = true;
            regionKeys_[rid] = key;
            refreshRegionLocked(entry);
        }
        const auto treeIt = treeChunkCounts_.find(tree.get());
        if (firstForTree) {
            treeChunkCounts_[tree.get()] = 1u;
            std::weak_ptr<CallbackToken> weak = callbackToken_;
            tree->setMutationCallback(
                [this, weak](const Octree& changedTree,
                             const std::vector<BoundingCube>& cubes) {
                    const auto token = weak.lock();
                    if (!token || !token->alive.load(std::memory_order_acquire))
                        return;
                    onTreeMutation(changedTree, cubes);
                });
            tree->setResetCallback([this, weak](const Octree& changedTree) {
                const auto token = weak.lock();
                if (!token || !token->alive.load(std::memory_order_acquire))
                    return;
                onTreeReset(changedTree);
            });
        } else {
            ++treeIt->second;
        }
        entries_.emplace(key, std::move(entry));
    }
    publishEvent(event);
    return ChunkResult::ok();
}

void ChunkResidencyManager::unregisterTreeInternal(const Octree* tree,
                                                  bool notify) {
    if (tree == nullptr) return;
    std::uint64_t cancellations = 0;
    cancelPendingForTreeBeforeRemoval(tree,
                                      ChunkPageOutRefusalReason::PageOutCancelled,
                                      &cancellations);
    pendingPageOutUnregisterCancellations_ += cancellations;
    std::vector<ChunkLifecycleEvent> events;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<ChunkKey> keys;
        for (const auto& [key, entry] : entries_) {
            if (entry.record.tree.get() == tree) keys.push_back(key);
        }
        for (const ChunkKey& key : keys) {
            auto it = entries_.find(key);
            if (it == entries_.end()) continue;
            Entry& entry = it->second;
            if (entry.record.pendingAttach) continue;
            if (pager_ != nullptr) pager_->unregisterSource(key);
            if (entry.regionRegistered && controller_ != nullptr &&
                config_.registerRegionsWithMemoryController) {
                controller_->regionResidency().eraseRegion(regionIdForKey(key));
            }
            regionKeys_.erase(regionIdForKey(key));
            for (auto ticketIt = loadTickets_.begin();
                 ticketIt != loadTickets_.end();) {
                if (ticketIt->second.key == key)
                    ticketIt = loadTickets_.erase(ticketIt);
                else
                    ++ticketIt;
            }
            if (notify) {
                ChunkLifecycleEvent event;
                event.kind = ChunkLifecycleEvent::Kind::Unregistered;
                event.key = key;
                event.revision = entry.record.currentRevision;
                event.persistedRevision = entry.record.persistedRevision;
                event.generation = entry.record.generation;
                events.push_back(event);
            }
            entries_.erase(it);
        }
        treeChunkCounts_.erase(tree);
    }
    Octree* mutableTree = const_cast<Octree*>(tree);
    mutableTree->setMutationCallback({});
    mutableTree->setResetCallback({});
    mutableTree->releaseResidencyOwner(this);
    for (const ChunkLifecycleEvent& event : events) publishEvent(event);
}

ChunkResult ChunkResidencyManager::unregisterChunk(const ChunkKey& key) {
    std::uint64_t pendingId = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto pit = pendingPageOutByKey_.find(key);
        if (pit != pendingPageOutByKey_.end()) pendingId = pit->second;
    }
    if (pendingId != 0u) {
        (void)cancelPageOutRequest(
            pendingId, ChunkPageOutRefusalReason::PageOutCancelled,
            "chunk unregistered while page-out pending");
        ++pendingPageOutUnregisterCancellations_;
    }
    std::vector<ChunkLifecycleEvent> events;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = entries_.find(key);
        if (it == entries_.end()) {
            return ChunkResult::fail(ChunkErrorCode::UnknownSource,
                                     "chunk key is not registered", key);
        }
        Entry& entry = it->second;
        if (entry.record.pinCount != 0u || entry.record.activeUsers != 0u ||
            entry.record.readerCount != 0u) {
            return ChunkResult::fail(
                ChunkErrorCode::InvalidState,
                "chunk still has pins/active users/reader guards", key);
        }
        if (entry.record.pendingAttach || entry.record.pendingDetach) {
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk operation is in progress", key);
        }
        if (pager_ != nullptr) pager_->unregisterSource(key);
        if (entry.regionRegistered && controller_ != nullptr &&
            config_.registerRegionsWithMemoryController) {
            controller_->regionResidency().eraseRegion(regionIdForKey(key));
        }
        regionKeys_.erase(regionIdForKey(key));
        for (auto ticketIt = loadTickets_.begin();
             ticketIt != loadTickets_.end();) {
            if (ticketIt->second.key == key)
                ticketIt = loadTickets_.erase(ticketIt);
            else
                ++ticketIt;
        }
        ChunkLifecycleEvent event;
        event.kind = ChunkLifecycleEvent::Kind::Unregistered;
        event.key = key;
        event.revision = entry.record.currentRevision;
        event.persistedRevision = entry.record.persistedRevision;
        event.generation = entry.record.generation;
        events.push_back(event);
        const Octree* tree = entry.record.tree.get();
        entries_.erase(it);
        auto treeIt = treeChunkCounts_.find(tree);
        if (treeIt != treeChunkCounts_.end() && treeIt->second > 0u) {
            --treeIt->second;
            if (treeIt->second == 0u) {
                treeChunkCounts_.erase(treeIt);
                if (tree != nullptr) {
                    Octree* mutableTree = const_cast<Octree*>(tree);
                    mutableTree->setMutationCallback({});
                    mutableTree->setResetCallback({});
                    mutableTree->releaseResidencyOwner(this);
                }
            }
        }
    }
    for (const ChunkLifecycleEvent& event : events) publishEvent(event);
    return ChunkResult::ok();
}

void ChunkResidencyManager::unregisterTree(const Octree& tree) {
    unregisterTreeInternal(&tree, true);
}

void ChunkResidencyManager::onTreeMutation(
    const Octree& tree, const std::vector<BoundingCube>& cubes) {
    if (cubes.empty()) return;
    std::vector<ChunkLifecycleEvent> events;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<ChunkKey> affected;
        for (const auto& [key, entry] : entries_) {
            (void)key;
            if (entry.record.tree.get() != &tree) continue;
            if (entry.record.residency != ChunkResidencyState::Resident &&
                entry.record.residency != ChunkResidencyState::Unloading)
                continue;
            bool touched = false;
            for (const BoundingCube& cube : cubes) {
                if (cubeInsideChunk(cube, entry.record.cubeMin,
                                    entry.record.cubeLength)) {
                    touched = true;
                    break;
                }
            }
            if (touched) affected.push_back(entry.record.key);
        }
        for (const ChunkKey& key : affected) {
            auto it = entries_.find(key);
            if (it == entries_.end()) continue;
            Entry& entry = it->second;
            if (pager_ == nullptr) continue;
            std::uint64_t revision = 0;
            ChunkResult dirty = pager_->markDirty(key, &revision);
            if (!dirty.success) continue;
            entry.record.currentRevision = revision;
            entry.record.dirty = true;
            entry.record.durability = ChunkDurabilityState::Dirty;
            ChunkLedgerState ledger;
            if (pager_->queryLedger(key, ledger).success)
                updateLedgerLocked(entry, ledger);
            entry.record.currentRevision = revision;
            entry.record.dirty = true;
            entry.record.durability =
                entry.record.saveInFlight ? ChunkDurabilityState::Saving
                                          : ChunkDurabilityState::Dirty;
            refreshRegionLocked(entry);
            ChunkLifecycleEvent event;
            event.kind = ChunkLifecycleEvent::Kind::Dirty;
            event.key = key;
            event.revision = revision;
            event.persistedRevision = entry.record.persistedRevision;
            event.generation = entry.record.generation;
            events.push_back(event);
        }
    }
    for (const ChunkLifecycleEvent& event : events) publishEvent(event);
}

void ChunkResidencyManager::onTreeReset(const Octree& tree) {
    std::uint64_t cancellations = 0;
    cancelPendingForTreeBeforeRemoval(&tree,
                                      ChunkPageOutRefusalReason::PageOutCancelled,
                                      &cancellations);
    pendingPageOutResetCancellations_ += cancellations;
    std::vector<ChunkLifecycleEvent> events;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& [key, entry] : entries_) {
            (void)key;
            if (entry.record.tree.get() != &tree) continue;
            if (pager_ != nullptr && entry.record.pagerLoadTicket != 0u)
                (void)pager_->cancelRequest(entry.record.pagerLoadTicket);
            entry.record.pagerLoadTicket = 0;
            entry.record.pendingLoadWaiters = 0;
            entry.record.pendingLoadTicket = 0;
            entry.record.loadInFlight = false;
            entry.record.pendingAttach = false;
            if (entry.record.residency == ChunkResidencyState::Loading ||
                entry.record.residency == ChunkResidencyState::Unloading)
                entry.record.residency = ChunkResidencyState::Failed;
            else if (entry.record.residency == ChunkResidencyState::Resident)
                entry.record.residency = ChunkResidencyState::Failed;
            if (pager_ != nullptr && entry.sourceRegistered) {
                std::uint64_t revision = 0;
                if (pager_->markDirty(entry.record.key, &revision).success)
                    entry.record.currentRevision = revision;
            }
            entry.record.dirty = true;
            entry.record.durability = ChunkDurabilityState::Dirty;
            entry.record.generation++;
            entry.record.lastLoadError = ChunkError::failure(
                ChunkErrorCode::InvalidState,
                "octree reset invalidated the registered chunk",
                entry.record.key, entry.record.currentRevision);
            entry.record.logicalResidentBytes = 0;
            entry.record.nodeCount = 0;
            entry.record.childBlockCount = 0;
            if (entry.regionRegistered && controller_ != nullptr &&
                config_.registerRegionsWithMemoryController) {
                controller_->regionResidency().abortPageIn(
                    regionIdForKey(entry.record.key), true);
            }
            refreshRegionLocked(entry);
            ChunkLifecycleEvent event;
            event.kind = ChunkLifecycleEvent::Kind::PageInFailed;
            event.key = entry.record.key;
            event.revision = entry.record.currentRevision;
            event.persistedRevision = entry.record.persistedRevision;
            event.generation = entry.record.generation;
            event.error = entry.record.lastLoadError;
            events.push_back(event);
        }
        for (auto ticketIt = loadTickets_.begin();
             ticketIt != loadTickets_.end();) {
            auto entryIt = entries_.find(ticketIt->second.key);
            if (entryIt == entries_.end() ||
                entryIt->second.record.tree.get() == &tree)
                ticketIt = loadTickets_.erase(ticketIt);
            else
                ++ticketIt;
        }
    }
    for (const ChunkLifecycleEvent& event : events) publishEvent(event);
}

ChunkResult ChunkResidencyManager::markDirty(const ChunkKey& key,
                                             std::uint64_t* outRevision) {
    ChunkLifecycleEvent event;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = entries_.find(key);
        if (it == entries_.end()) {
            return ChunkResult::fail(ChunkErrorCode::UnknownSource,
                                     "chunk key is not registered", key);
        }
        if (pager_ == nullptr) {
            return ChunkResult::fail(ChunkErrorCode::UnsupportedOperation,
                                     "chunk residency manager has no pager",
                                     key);
        }
        std::uint64_t revision = 0;
        ChunkResult dirty = pager_->markDirty(key, &revision);
        if (!dirty.success) return dirty;
        Entry& entry = it->second;
        entry.record.currentRevision = revision;
        entry.record.dirty = true;
        entry.record.durability = ChunkDurabilityState::Dirty;
        entry.record.saveRequested = false;
        if (outRevision != nullptr) *outRevision = revision;
        refreshRegionLocked(entry);
        event.kind = ChunkLifecycleEvent::Kind::Dirty;
        event.key = key;
        event.revision = revision;
        event.persistedRevision = entry.record.persistedRevision;
        event.generation = entry.record.generation;
    }
    publishEvent(event);
    return ChunkResult::ok();
}

ChunkResult ChunkResidencyManager::requestSave(const ChunkKey& key,
                                               ChunkPriority priority,
                                               std::uint64_t* outRequestId) {
    ChunkLifecycleEvent event;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = entries_.find(key);
        if (it == entries_.end()) {
            return ChunkResult::fail(ChunkErrorCode::UnknownSource,
                                     "chunk key is not registered", key);
        }
        Entry& entry = it->second;
        if (entry.record.residency != ChunkResidencyState::Resident ||
            !entry.sourceRegistered) {
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "only resident chunks can be saved", key);
        }
        if (pager_ == nullptr) {
            return ChunkResult::fail(ChunkErrorCode::UnsupportedOperation,
                                     "chunk residency manager has no pager",
                                     key);
        }
        std::uint64_t ticket = 0;
        ChunkResult result = pager_->requestSave(key, priority, &ticket);
        if (!result.success) return result;
        entry.record.saveRequested = true;
        entry.record.saveInFlight = true;
        entry.record.durability = ChunkDurabilityState::Saving;
        ++savesRequested_;
        refreshRegionLocked(entry);
        if (outRequestId != nullptr) *outRequestId = ticket;
        event.kind = ChunkLifecycleEvent::Kind::SaveRequested;
        event.key = key;
        event.revision = entry.record.currentRevision;
        event.persistedRevision = entry.record.persistedRevision;
        event.generation = entry.record.generation;
    }
    publishEvent(event);
    return ChunkResult::ok();
}

ChunkResult ChunkResidencyManager::requestPageIn(
    const ChunkKey& key, ChunkPriority priority, std::uint64_t* outTicket) {
    {
        std::string blockedReason;
        ChunkPageOutRefusalReason blockedReasonCode =
            ChunkPageOutRefusalReason::None;
        if (transitionsBlocked(&blockedReason, &blockedReasonCode)) {
            return ChunkResult::fail(
                ChunkErrorCode::UnsupportedOperation,
                blockedReason.empty() ? "residency transitions are blocked"
                                      : blockedReason,
                key);
        }
    }
    ChunkLifecycleEvent event;
    std::string failMessage;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = entries_.find(key);
        if (it == entries_.end()) {
            return ChunkResult::fail(ChunkErrorCode::UnknownSource,
                                     "chunk key is not registered", key);
        }
        Entry& entry = it->second;
        if (entry.record.residency == ChunkResidencyState::Resident) {
            return ChunkResult::ok();
        }
        if (entry.record.residency == ChunkResidencyState::Unloading) {
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk is unloading", key);
        }
        if (entry.record.residency == ChunkResidencyState::Loading) {
            ++entry.record.pendingLoadWaiters;
            const std::uint64_t ticket = nextManagerTicket_++;
            loadTickets_[ticket] = LoadTicketInfo{key};
            entry.record.pendingLoadTicket = ticket;
            ++pageInCoalesced_;
            if (outTicket != nullptr) *outTicket = ticket;
            refreshRegionLocked(entry);
            return ChunkResult::ok();
        }
        if (pager_ == nullptr) {
            return ChunkResult::fail(ChunkErrorCode::UnsupportedOperation,
                                     "chunk residency manager has no pager",
                                     key);
        }
        if (!entry.record.hasPersistedFile) {
            return ChunkResult::fail(ChunkErrorCode::ChunkNotFound,
                                     "chunk has no persisted file to page in",
                                     key);
        }
        if (!entry.record.persistedLosslessExact ||
            entry.record.representation ==
                ChunkRepresentationKind::NativeCompressed ||
            entry.record.persistedKind == ChunkPayloadKind::SdfCmp01Native) {
            return ChunkResult::fail(
                ChunkErrorCode::UnsupportedOperation,
                "persisted representation is not an exact octree", key);
        }
        if (controller_ != nullptr && config_.enablePressurePolicy) {
            const MemoryPressureLevel level = controller_->pressureLevel();
            const bool suppress =
                (level >= MemoryPressureLevel::High &&
                 priority <= ChunkPriority::Prefetch) ||
                (level >= MemoryPressureLevel::Critical &&
                 priority < ChunkPriority::High);
            if (suppress) {
                entry.record.deferredLoad = true;
                entry.record.deferredLoadPriority = priority;
                ++pageInSuppressed_;
                entry.record.lastLoadError = ChunkError::failure(
                    ChunkErrorCode::MemoryBudgetUnavailable,
                    "page-in suppressed by memory pressure", key);
                refreshRegionLocked(entry);
                return ChunkResult::fail(
                    ChunkErrorCode::MemoryBudgetUnavailable,
                    "page-in suppressed by memory pressure", key);
            }
        }
        std::uint64_t pagerTicket = 0;
        ChunkResult result = pager_->requestLoad(key, priority, &pagerTicket);
        if (!result.success) {
            entry.record.lastLoadError = result.error;
            if (result.error.code == ChunkErrorCode::IoOpenFailed ||
                result.error.code == ChunkErrorCode::HeaderTruncated)
                ++missingFiles_;
            return result;
        }
        entry.record.residency = ChunkResidencyState::Loading;
        entry.record.loadInFlight = true;
        entry.record.pendingAttach = false;
        entry.record.deferredLoad = false;
        entry.record.pendingLoadWaiters = 1;
        entry.record.pagerLoadTicket = pagerTicket;
        entry.record.lastLoadError = ChunkError::success();
        const std::uint64_t ticket = nextManagerTicket_++;
        loadTickets_[ticket] = LoadTicketInfo{key};
        entry.record.pendingLoadTicket = ticket;
        ++pageInRequests_;
        if (entry.regionRegistered && controller_ != nullptr &&
            config_.registerRegionsWithMemoryController) {
            controller_->regionResidency().beginPageIn(
                regionIdForKey(key));
        }
        refreshRegionLocked(entry);
        if (outTicket != nullptr) *outTicket = ticket;
        event.kind = ChunkLifecycleEvent::Kind::PageInRequested;
        event.key = key;
        event.revision = entry.record.currentRevision;
        event.persistedRevision = entry.record.persistedRevision;
        event.generation = entry.record.generation;
    }
    publishEvent(event);
    return ChunkResult::ok();
}

ChunkResult ChunkResidencyManager::cancelLoadRequest(std::uint64_t ticket) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto ticketIt = loadTickets_.find(ticket);
    if (ticketIt == loadTickets_.end()) {
        return ChunkResult::fail(ChunkErrorCode::InvalidArgument,
                                 "unknown or completed page-in ticket");
    }
    const ChunkKey key = ticketIt->second.key;
    loadTickets_.erase(ticketIt);
    auto it = entries_.find(key);
    if (it == entries_.end()) {
        return ChunkResult::fail(ChunkErrorCode::UnknownSource,
                                 "chunk key is not registered", key);
    }
    Entry& entry = it->second;
    if (entry.record.residency != ChunkResidencyState::Loading) {
        return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                 "page-in request is no longer pending", key);
    }
    if (entry.record.pendingLoadWaiters > 0u)
        --entry.record.pendingLoadWaiters;
    if (entry.record.pendingLoadWaiters == 0u) {
        if (entry.record.pagerLoadTicket != 0u && pager_ != nullptr)
            (void)pager_->cancelRequest(entry.record.pagerLoadTicket);
        for (auto ticketScan = loadTickets_.begin();
             ticketScan != loadTickets_.end();) {
            if (ticketScan->second.key == key)
                ticketScan = loadTickets_.erase(ticketScan);
            else
                ++ticketScan;
        }
        entry.record.pagerLoadTicket = 0;
        entry.record.pendingLoadTicket = 0;
        entry.record.loadInFlight = false;
        entry.record.pendingAttach = false;
        entry.record.residency = entry.record.hasPersistedFile
                                     ? ChunkResidencyState::PagedOut
                                     : ChunkResidencyState::Failed;
        entry.record.lastLoadError = ChunkError::failure(
            ChunkErrorCode::Cancelled, "page-in cancelled", key);
        ++pageInCancelled_;
        if (entry.regionRegistered && controller_ != nullptr &&
            config_.registerRegionsWithMemoryController) {
            controller_->regionResidency().abortPageIn(
                regionIdForKey(key), false);
        }
        refreshRegionLocked(entry);
    }
    return ChunkResult::ok();
}

bool ChunkResidencyManager::tryAcquirePin(const ChunkKey& key,
                                          ChunkResidencyPin& out) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(key);
    if (it == entries_.end()) return false;
    Entry& entry = it->second;
    if (entry.record.residency != ChunkResidencyState::Resident ||
        entry.record.pendingDetach || entry.record.pinCount ==
                                          std::numeric_limits<std::uint32_t>::max())
        return false;
    ++entry.record.pinCount;
    if (entry.regionRegistered && controller_ != nullptr &&
        config_.registerRegionsWithMemoryController) {
        (void)controller_->regionResidency().pin(regionIdForKey(key));
    }
    refreshRegionLocked(entry);
    out.manager_ = this;
    out.key_ = key;
    out.valid_ = true;
    return true;
}

bool ChunkResidencyManager::tryAcquireLease(const ChunkKey& key,
                                            ChunkResidencyLease& out) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(key);
    if (it == entries_.end()) return false;
    Entry& entry = it->second;
    if (entry.record.residency != ChunkResidencyState::Resident ||
        entry.record.pendingDetach ||
        entry.record.activeUsers == std::numeric_limits<std::uint32_t>::max())
        return false;
    ++entry.record.activeUsers;
    if (entry.regionRegistered && controller_ != nullptr &&
        config_.registerRegionsWithMemoryController) {
        (void)controller_->regionResidency().acquireUser(regionIdForKey(key));
    }
    refreshRegionLocked(entry);
    out.manager_ = this;
    out.key_ = key;
    out.readerGuard_ = false;
    out.valid_ = true;
    return true;
}

bool ChunkResidencyManager::tryAcquireReaderGuard(const ChunkKey& key,
                                                  ChunkResidencyLease& out) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(key);
    if (it == entries_.end()) return false;
    Entry& entry = it->second;
    if (entry.record.residency != ChunkResidencyState::Resident ||
        entry.record.pendingDetach ||
        entry.record.readerCount == std::numeric_limits<std::uint32_t>::max())
        return false;
    ++entry.record.readerCount;
    if (entry.regionRegistered && controller_ != nullptr &&
        config_.registerRegionsWithMemoryController) {
        (void)controller_->regionResidency().acquireUser(regionIdForKey(key));
    }
    refreshRegionLocked(entry);
    out.manager_ = this;
    out.key_ = key;
    out.readerGuard_ = true;
    out.valid_ = true;
    return true;
}

void ChunkResidencyManager::releasePin(const ChunkKey& key) noexcept {
    try {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = entries_.find(key);
        if (it == entries_.end()) return;
        Entry& entry = it->second;
        if (entry.record.pinCount > 0u) --entry.record.pinCount;
        if (entry.regionRegistered && controller_ != nullptr &&
            config_.registerRegionsWithMemoryController) {
            (void)controller_->regionResidency().unpin(regionIdForKey(key));
        }
        refreshRegionLocked(entry);
    } catch (...) {
    }
}

void ChunkResidencyManager::releaseLease(const ChunkKey& key,
                                         bool reader) noexcept {
    try {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = entries_.find(key);
        if (it == entries_.end()) return;
        Entry& entry = it->second;
        if (reader) {
            if (entry.record.readerCount > 0u) --entry.record.readerCount;
        } else {
            if (entry.record.activeUsers > 0u) --entry.record.activeUsers;
        }
        if (entry.regionRegistered && controller_ != nullptr &&
            config_.registerRegionsWithMemoryController) {
            (void)controller_->regionResidency().releaseUser(
                regionIdForKey(key));
        }
        refreshRegionLocked(entry);
    } catch (...) {
    }
}

void ChunkResidencyManager::touch(const ChunkKey& key, float cameraDistance) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(key);
    if (it == entries_.end()) return;
    Entry& entry = it->second;
    entry.record.lastUseTick = ++tick_;
    if (cameraDistance >= 0.0f) entry.record.cameraDistance = cameraDistance;
    if (entry.regionRegistered && controller_ != nullptr &&
        config_.registerRegionsWithMemoryController) {
        (void)controller_->regionResidency().touch(regionIdForKey(key),
                                                   entry.record.cameraDistance);
    }
    refreshRegionLocked(entry);
}

ChunkResult ChunkResidencyManager::syncLedger(const ChunkKey& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(key);
    if (it == entries_.end()) {
        return ChunkResult::fail(ChunkErrorCode::UnknownSource,
                                 "chunk key is not registered", key);
    }
    if (pager_ == nullptr) {
        return ChunkResult::fail(ChunkErrorCode::UnsupportedOperation,
                                 "chunk residency manager has no pager", key);
    }
    ChunkLedgerState ledger;
    ChunkResult result = pager_->queryLedger(key, ledger);
    if (!result.success) return result;
    updateLedgerLocked(it->second, ledger);
    refreshRegionLocked(it->second);
    return ChunkResult::ok();
}

void ChunkResidencyManager::fillPendingRecordLocked(Entry& entry) const {
    auto pit = pendingPageOuts_.find(entry.record.pendingPageOutRequestId);
    if (pit == pendingPageOuts_.end()) {
        entry.record.pendingPageOutRequestId = 0;
        entry.record.pendingPageOutPhase = ChunkPageOutPhase::None;
        entry.record.pendingGateTicket = 0;
        entry.record.pendingPageOutAgeTicks = 0;
        entry.record.pendingGateReason.clear();
        return;
    }
    const PendingPageOut& pending = pit->second;
    entry.record.pendingPageOutRequestId = pending.requestId;
    entry.record.pendingPageOutPhase = pending.phase;
    entry.record.pendingGateTicket = pending.gateTicket;
    entry.record.pendingPageOutAgeTicks =
        tick_ >= pending.createdTick ? tick_ - pending.createdTick : 0u;
    entry.record.pendingGateReason = pending.lastMessage;
}

bool ChunkResidencyManager::validatePersistedHeaderOutsideLocks(
    const ChunkKey& key, std::uint64_t expectedRevision,
    ChunkPageOutRefusalReason* outReason, std::string* outMessage) const {
    if (!store_) {
        if (outReason) *outReason = ChunkPageOutRefusalReason::NotPersisted;
        if (outMessage) *outMessage = "residency manager has no chunk store";
        return false;
    }
    ChunkFileHeader header;
    ChunkResult headerResult = store_->readChunkHeader(key, header);
    if (!headerResult.success) {
        if (outReason) *outReason = ChunkPageOutRefusalReason::NotPersisted;
        if (outMessage)
            *outMessage = "persisted chunk file is missing or unreadable";
        return false;
    }
    if (header.spec().chunkRevision != expectedRevision) {
        if (outReason)
            *outReason = ChunkPageOutRefusalReason::PersistedRevisionMismatch;
        if (outMessage)
            *outMessage = "persisted file revision differs from ledger";
        return false;
    }
    if (header.spec().payloadKind != ChunkPayloadKind::OctreeGzip) {
        if (outReason)
            *outReason = ChunkPageOutRefusalReason::RepresentationNotExact;
        if (outMessage)
            *outMessage = "persisted file representation is not exact octree";
        return false;
    }
    return true;
}

void ChunkResidencyManager::abortPendingPageOut(
    std::uint64_t requestId, ChunkPageOutRefusalReason reason,
    const std::string& message) {
    PendingPageOut pendingCopy;
    ChunkQuiescenceRequest request;
    ChunkExternalConsumerGate* gate = nullptr;
    bool hadPending = false;
    bool restored = false;
    ChunkLifecycleEvent event;
    bool haveEvent = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = pendingPageOuts_.find(requestId);
        if (it == pendingPageOuts_.end()) return;
        if (it->second.detachInProgress) return;
        pendingCopy = it->second;
        hadPending = true;
        pendingPageOuts_.erase(it);
        pendingPageOutByKey_.erase(pendingCopy.key);
        auto entryIt = entries_.find(pendingCopy.key);
        if (entryIt != entries_.end()) {
            Entry& entry = entryIt->second;
            ChunkResidencyRecord& record = entry.record;
            if (record.generation == pendingCopy.expectedGeneration &&
                record.residency == ChunkResidencyState::Unloading &&
                record.pendingPageOutRequestId == requestId) {
                record.residency = ChunkResidencyState::Resident;
                record.pendingDetach = false;
                if (entry.regionRegistered && controller_ != nullptr &&
                    config_.registerRegionsWithMemoryController) {
                    (void)controller_->regionResidency().abortPageOut(
                        regionIdForKey(pendingCopy.key));
                }
                restored = true;
                ++pendingPageOutAborts_;
            }
            record.pendingPageOutRequestId = 0;
            record.pendingPageOutPhase = ChunkPageOutPhase::None;
            record.pendingGateTicket = 0;
            record.pendingPageOutAgeTicks = 0;
            record.pendingGateReason.clear();
            record.lastPageOutRefusal = reason;
            record.lastMessage = message;
            if (restored) {
                refreshRegionLocked(entry);
                event.kind = ChunkLifecycleEvent::Kind::PageOutAborted;
                event.key = pendingCopy.key;
                event.revision = record.currentRevision;
                event.persistedRevision = record.persistedRevision;
                event.generation = record.generation;
                event.refusalReason = reason;
                event.message = message;
                event.error = ChunkError::failure(
                    reason == ChunkPageOutRefusalReason::PageOutCancelled
                        ? ChunkErrorCode::Cancelled
                        : ChunkErrorCode::InvalidState,
                    message, pendingCopy.key, record.currentRevision);
                haveEvent = true;
            }
        }
        gate = gate_;
    }
    (void)hadPending;
    request.requestId = pendingCopy.requestId;
    request.key = pendingCopy.key;
    request.generation = pendingCopy.expectedGeneration;
    request.treeGeneration = pendingCopy.expectedTreeGeneration;
    if (pendingCopy.gateStarted && gate != nullptr) {
        try {
            gate->cancelPageOut(pendingCopy.gateTicket, request);
        } catch (...) {
        }
    }
    refusal(reason, pendingCopy.key, nullptr, message.c_str());
    if (haveEvent) publishEvent(event);
}

ChunkResult ChunkResidencyManager::requestPageOut(
    const ChunkKey& key, std::uint64_t* outRequestId) {
    if (outRequestId != nullptr) *outRequestId = 0;
    std::shared_ptr<Octree> tree;
    glm::vec3 cubeMin{0.0f};
    float cubeLength = 0.0f;
    std::uint64_t expectedGeneration = 0;
    std::uint64_t requestId = 0;
    ChunkLifecycleEvent requestedEvent;
    ChunkSnapshot ignoredSnapshot;
    (void)ignoredSnapshot;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (shuttingDown_) {
            return ChunkResult::fail(ChunkErrorCode::PagerStopped,
                                     "chunk residency manager is shut down",
                                     key);
        }
        auto it = entries_.find(key);
        if (it == entries_.end()) {
            refusal(ChunkPageOutRefusalReason::NotRegistered, key, nullptr,
                    "chunk is not registered");
            return ChunkResult::fail(ChunkErrorCode::UnknownSource,
                                     "chunk key is not registered", key);
        }
        Entry& entry = it->second;
        ChunkResidencyRecord& record = entry.record;
        auto recordRefusal = [&](ChunkPageOutRefusalReason r,
                                 const ChunkKey&,
                                 ChunkPageOutRefusalReason*,
                                 const char* msg) {
            record.lastPageOutRefusal = r;
            record.lastMessage = msg != nullptr ? msg : "";
            refusal(r, key, nullptr, msg);
        };
        if (pendingPageOutByKey_.find(key) != pendingPageOutByKey_.end()) {
            recordRefusal(ChunkPageOutRefusalReason::Unloading, key, nullptr,
                    "chunk already has a pending page-out request");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk already has a pending page-out request",
                                     key);
        }
        if (record.residency == ChunkResidencyState::Unloading) {
            recordRefusal(ChunkPageOutRefusalReason::Unloading, key, nullptr,
                    "chunk is already unloading");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk is already unloading", key);
        }
        if (record.residency == ChunkResidencyState::Loading) {
            recordRefusal(ChunkPageOutRefusalReason::LoadingInFlight, key, nullptr,
                    "chunk is loading");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk is loading", key);
        }
        if (record.residency != ChunkResidencyState::Resident) {
            recordRefusal(ChunkPageOutRefusalReason::NotResident, key, nullptr,
                    "chunk is not resident");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk is not resident", key);
        }
        if (pager_ == nullptr) {
            recordRefusal(ChunkPageOutRefusalReason::TreeUnavailable, key, nullptr,
                    "no pager");
            return ChunkResult::fail(ChunkErrorCode::UnsupportedOperation,
                                     "chunk residency manager has no pager",
                                     key);
        }
        tree = record.tree;
        if (!tree) {
            recordRefusal(ChunkPageOutRefusalReason::TreeUnavailable, key, nullptr,
                    "chunk has no tree");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk has no tree", key);
        }
        cubeMin = record.cubeMin;
        cubeLength = record.cubeLength;
        ChunkLedgerState ledger;
        if (pager_->queryLedger(key, ledger).success)
            updateLedgerLocked(entry, ledger);
        if (record.pinCount != 0u) {
            recordRefusal(ChunkPageOutRefusalReason::Pinned, key, nullptr,
                    "chunk is pinned");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk is pinned", key);
        }
        if (record.activeUsers != 0u) {
            recordRefusal(ChunkPageOutRefusalReason::ActiveUsers, key, nullptr,
                    "chunk has active users");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk has active users", key);
        }
        if (record.readerCount != 0u) {
            recordRefusal(ChunkPageOutRefusalReason::ReaderGuard, key, nullptr,
                    "chunk has reader guards");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk has reader guards", key);
        }
        if (record.saveInFlight ||
            ledger.saveState == ChunkSaveState::Saving ||
            ledger.saveState == ChunkSaveState::Queued) {
            recordRefusal(ChunkPageOutRefusalReason::SavingInFlight, key, nullptr,
                    "chunk save is in flight");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk save is in flight", key);
        }
        bool keyHasLoadTicket = false;
        for (const auto& [ticketId, info] : loadTickets_) {
            (void)ticketId;
            if (info.key == key) {
                keyHasLoadTicket = true;
                break;
            }
        }
        if (record.loadInFlight ||
            ledger.loadState == ChunkLoadState::Loading ||
            ledger.loadState == ChunkLoadState::Queued || keyHasLoadTicket) {
            recordRefusal(ChunkPageOutRefusalReason::LoadingInFlight, key, nullptr,
                    "chunk load is in flight");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk load is in flight", key);
        }
        if (record.representation != ChunkRepresentationKind::ExactOctree ||
            !record.persistedLosslessExact) {
            recordRefusal(ChunkPageOutRefusalReason::RepresentationNotExact, key,
                    nullptr, "persisted representation is not exact octree");
            return ChunkResult::fail(
                ChunkErrorCode::UnsupportedOperation,
                "persisted representation is not exact octree", key);
        }
        if (!record.hasPersistedFile || !ledger.hasPersistedFile ||
            record.persistedRevision == 0u) {
            recordRefusal(ChunkPageOutRefusalReason::NotPersisted, key, nullptr,
                    "chunk has no durable persisted file");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk has no durable persisted file",
                                     key);
        }
        if (record.dirty || ledger.dirty) {
            recordRefusal(ChunkPageOutRefusalReason::Dirty, key, nullptr,
                    "chunk has unsaved changes");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk has unsaved changes", key);
        }
        if (record.persistedRevision != record.currentRevision ||
            ledger.persistedRevision != ledger.currentRevision) {
            recordRefusal(ChunkPageOutRefusalReason::PersistedRevisionMismatch, key,
                    nullptr,
                    "persisted revision does not match live revision");
            return ChunkResult::fail(
                ChunkErrorCode::InvalidState,
                "persisted revision does not match live revision", key);
        }
        requestId = nextManagerTicket_++;
        expectedGeneration = record.generation;
        const std::uint64_t treeGeneration = tree->structureGeneration();
        record.residency = ChunkResidencyState::Unloading;
        record.pendingDetach = true;
        record.pendingPageOutRequestId = requestId;
        record.pendingPageOutPhase = ChunkPageOutPhase::Preparing;
        record.pendingGateTicket = 0;
        record.pendingPageOutAgeTicks = 0;
        record.pendingGateReason.clear();
        record.lastPageOutRefusal = ChunkPageOutRefusalReason::None;
        record.lastMessage.clear();
        PendingPageOut pending;
        pending.requestId = requestId;
        pending.key = key;
        pending.tree = tree;
        pending.cubeMin = cubeMin;
        pending.cubeLength = cubeLength;
        pending.expectedGeneration = expectedGeneration;
        pending.expectedTreeGeneration = treeGeneration;
        pending.phase = ChunkPageOutPhase::Preparing;
        pending.createdTick = ++tick_;
        pending.lastPollTick = pending.createdTick;
        pendingPageOuts_.emplace(requestId, pending);
        pendingPageOutByKey_[key] = requestId;
        ++pageOutAttempts_;
        if (entry.regionRegistered && controller_ != nullptr &&
            config_.registerRegionsWithMemoryController) {
            (void)controller_->regionResidency().beginPageOut(
                regionIdForKey(key));
        }
        refreshRegionLocked(entry);
        requestedEvent.kind = ChunkLifecycleEvent::Kind::PageOutRequested;
        requestedEvent.key = key;
        requestedEvent.revision = record.currentRevision;
        requestedEvent.persistedRevision = record.persistedRevision;
        requestedEvent.generation = expectedGeneration;
    }
    if (outRequestId != nullptr) *outRequestId = requestId;
    publishEvent(requestedEvent);

    // Persisted header validation is intentionally outside manager metadata
    // lock and before provider work, so a missing/corrupt file never invokes
    // the renderer gate and no metadata lock is held across file I/O.
    std::uint64_t expectedPersistedRevision = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto pit = pendingPageOuts_.find(requestId);
        auto eit = entries_.find(key);
        if (pit == pendingPageOuts_.end() || eit == entries_.end())
            return ChunkResult::fail(ChunkErrorCode::Cancelled,
                                     "page-out request was cancelled", key);
        expectedPersistedRevision = eit->second.record.persistedRevision;
    }
    ChunkPageOutRefusalReason headerReason = ChunkPageOutRefusalReason::None;
    std::string headerMessage;
    if (!validatePersistedHeaderOutsideLocks(key, expectedPersistedRevision,
                                             &headerReason,
                                             &headerMessage)) {
        abortPendingPageOut(requestId, headerReason, headerMessage);
        return ChunkResult::fail(ChunkErrorCode::InvalidState, headerMessage,
                                 key);
    }

    ChunkExternalConsumerGate* gate = nullptr;
    ChunkQuiescenceRequest request;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto pit = pendingPageOuts_.find(requestId);
        if (pit == pendingPageOuts_.end()) {
            return ChunkResult::fail(ChunkErrorCode::Cancelled,
                                     "page-out request was cancelled", key);
        }
        gate = gate_;
        request.requestId = requestId;
        request.key = key;
        request.generation = pit->second.expectedGeneration;
        request.treeGeneration = pit->second.expectedTreeGeneration;
        if (gate == nullptr) {
            // Drop reservation outside lock through abortPendingPageOut; it
            // sees gateStarted=false and skips provider cancellation.
        }
    }
    if (gate == nullptr) {
        abortPendingPageOut(requestId,
                            ChunkPageOutRefusalReason::ExternalConsumerGateMissing,
                            "no external-consumer quiescence gate registered");
        return ChunkResult::fail(
            ChunkErrorCode::UnsupportedOperation,
            "no external-consumer quiescence gate registered", key);
    }

    ChunkQuiescenceStatus status = ChunkQuiescenceStatus::Refused;
    std::uint64_t ticket = requestId;
    std::string gateMessage;
    ChunkPageOutRefusalReason gateRefusal = ChunkPageOutRefusalReason::None;
    bool gateThrew = false;
    try {
        status = gate->beginPageOut(request, &ticket, &gateMessage,
                                    &gateRefusal);
    } catch (...) {
        gateThrew = true;
        status = ChunkQuiescenceStatus::Refused;
        gateMessage = "external-consumer gate threw during beginPageOut";
        gateRefusal = ChunkPageOutRefusalReason::ExternalConsumerUnavailable;
    }
    if (gateThrew) {
        // Mark ticket started so abortPendingPageOut calls cancel if needed.
    }
    bool requestVanished = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto pit = pendingPageOuts_.find(requestId);
        if (pit == pendingPageOuts_.end()) {
            requestVanished = true;
        } else {
            pit->second.gateStarted = true;
            pit->second.gateTicket = ticket;
            pit->second.lastPollTick = tick_;
            pit->second.lastMessage = gateMessage;
            if (status == ChunkQuiescenceStatus::Pending) {
                pit->second.phase = ChunkPageOutPhase::Preparing;
                pit->second.lastReason =
                    ChunkPageOutRefusalReason::ExternalConsumerNotQuiescent;
            } else if (status == ChunkQuiescenceStatus::Ready) {
                pit->second.phase = ChunkPageOutPhase::ReadyToDetach;
                pit->second.lastReason = ChunkPageOutRefusalReason::None;
            } else {
                pit->second.lastReason =
                    gateRefusal != ChunkPageOutRefusalReason::None
                        ? gateRefusal
                        : ChunkPageOutRefusalReason::
                              ExternalConsumerNotQuiescent;
            }
            auto eit = entries_.find(key);
            if (eit != entries_.end()) {
                ChunkResidencyRecord& record = eit->second.record;
                record.pendingPageOutPhase = pit->second.phase;
                record.pendingGateTicket = ticket;
                record.pendingGateReason =
                    status == ChunkQuiescenceStatus::Pending
                        ? gateMessage
                        : std::string();
                if (status == ChunkQuiescenceStatus::Pending)
                    record.lastPageOutRefusal =
                        ChunkPageOutRefusalReason::ExternalConsumerNotQuiescent;
                refreshRegionLocked(eit->second);
            }
        }
    }
    if (requestVanished) {
        try {
            gate->cancelPageOut(ticket, request);
        } catch (...) {
        }
        return ChunkResult::fail(ChunkErrorCode::Cancelled,
                                 "page-out request was cancelled", key);
    }
    if (status == ChunkQuiescenceStatus::Pending) {
        return ChunkResult::ok();
    }
    if (status == ChunkQuiescenceStatus::Refused) {
        if (gateRefusal == ChunkPageOutRefusalReason::None)
            gateRefusal =
                gateThrew
                    ? ChunkPageOutRefusalReason::ExternalConsumerUnavailable
                    : ChunkPageOutRefusalReason::ExternalConsumerNotQuiescent;
        if (gateMessage.empty())
            gateMessage = gateThrew
                              ? "external-consumer gate threw"
                              : "external consumers not quiescent";
        abortPendingPageOut(requestId, gateRefusal, gateMessage);
        return ChunkResult::fail(
            gateRefusal == ChunkPageOutRefusalReason::ExternalConsumerUnavailable
                ? ChunkErrorCode::InvalidState
                : ChunkErrorCode::InvalidState,
            gateMessage, key);
    }
    return ChunkResult::ok();
}

ChunkResult ChunkResidencyManager::attemptDetachPending(
    std::uint64_t requestId) {
    std::shared_ptr<Octree> tree;
    glm::vec3 cubeMin{0.0f};
    float cubeLength = 0.0f;
    ChunkKey key;
    std::uint64_t expectedGeneration = 0;
    std::uint64_t expectedTreeGeneration = 0;
    std::uint64_t expectedPersistedRevision = 0;
    ChunkLifecycleEvent event;
    bool eventReady = false;
    bool failed = false;
    ChunkPageOutRefusalReason failureReason = ChunkPageOutRefusalReason::None;
    std::string failureMessage;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto pit = pendingPageOuts_.find(requestId);
        if (pit == pendingPageOuts_.end()) return ChunkResult::ok();
        PendingPageOut& pending = pit->second;
        if (pending.phase != ChunkPageOutPhase::ReadyToDetach ||
            pending.detachInProgress)
            return ChunkResult::ok();
        key = pending.key;
        tree = pending.tree;
        cubeMin = pending.cubeMin;
        cubeLength = pending.cubeLength;
        expectedGeneration = pending.expectedGeneration;
        expectedTreeGeneration = pending.expectedTreeGeneration;
        auto it = entries_.find(key);
        if (it == entries_.end()) {
            pending.detachInProgress = false;
            failed = true;
            failureReason = ChunkPageOutRefusalReason::NotRegistered;
            failureMessage = "chunk is not registered";
        } else {
            Entry& entry = it->second;
            ChunkResidencyRecord& record = entry.record;
            expectedPersistedRevision = record.persistedRevision;
            ChunkLedgerState ledger;
            if (pager_ != nullptr &&
                pager_->queryLedger(key, ledger).success)
                updateLedgerLocked(entry, ledger);
            if (record.generation != expectedGeneration ||
                record.residency != ChunkResidencyState::Unloading ||
                record.pendingPageOutRequestId != requestId) {
                pending.detachInProgress = false;
                failed = true;
                failureReason = ChunkPageOutRefusalReason::StaleGeneration;
                failureMessage = "chunk generation changed before detach";
            } else if (record.pinCount != 0u) {
                pending.detachInProgress = false;
                failed = true;
                failureReason = ChunkPageOutRefusalReason::Pinned;
                failureMessage = "chunk is pinned";
            } else if (record.activeUsers != 0u) {
                pending.detachInProgress = false;
                failed = true;
                failureReason = ChunkPageOutRefusalReason::ActiveUsers;
                failureMessage = "chunk has active users";
            } else if (record.readerCount != 0u) {
                pending.detachInProgress = false;
                failed = true;
                failureReason = ChunkPageOutRefusalReason::ReaderGuard;
                failureMessage = "chunk has reader guards";
            } else if (record.saveInFlight || ledger.saveState ==
                                                     ChunkSaveState::Saving ||
                       ledger.saveState == ChunkSaveState::Queued) {
                pending.detachInProgress = false;
                failed = true;
                failureReason = ChunkPageOutRefusalReason::SavingInFlight;
                failureMessage = "chunk save is in flight";
            } else if (record.loadInFlight ||
                       ledger.loadState == ChunkLoadState::Loading ||
                       ledger.loadState == ChunkLoadState::Queued) {
                pending.detachInProgress = false;
                failed = true;
                failureReason = ChunkPageOutRefusalReason::LoadingInFlight;
                failureMessage = "chunk load is in flight";
            } else if (record.dirty || ledger.dirty) {
                pending.detachInProgress = false;
                failed = true;
                failureReason = ChunkPageOutRefusalReason::Dirty;
                failureMessage = "chunk has unsaved changes";
            } else if (record.persistedRevision != record.currentRevision ||
                       ledger.persistedRevision != ledger.currentRevision) {
                pending.detachInProgress = false;
                failed = true;
                failureReason =
                    ChunkPageOutRefusalReason::PersistedRevisionMismatch;
                failureMessage =
                    "persisted revision does not match live revision";
            } else if (record.representation !=
                           ChunkRepresentationKind::ExactOctree ||
                       !record.persistedLosslessExact) {
                pending.detachInProgress = false;
                failed = true;
                failureReason =
                    ChunkPageOutRefusalReason::RepresentationNotExact;
                failureMessage =
                    "persisted representation is not exact octree";
            } else if (!record.hasPersistedFile || !ledger.hasPersistedFile ||
                       record.persistedRevision == 0u) {
                pending.detachInProgress = false;
                failed = true;
                failureReason = ChunkPageOutRefusalReason::NotPersisted;
                failureMessage = "chunk has no durable persisted file";
            } else {
                pending.detachInProgress = true;
            }
        }
    }
    if (failed) {
        abortPendingPageOut(requestId, failureReason, failureMessage);
        return ChunkResult::fail(ChunkErrorCode::InvalidState, failureMessage,
                                 key);
    }
    if (!tree) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto pit = pendingPageOuts_.find(requestId);
            if (pit != pendingPageOuts_.end())
                pit->second.detachInProgress = false;
        }
        abortPendingPageOut(requestId, ChunkPageOutRefusalReason::TreeUnavailable,
                            "chunk has no tree");
        return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                 "chunk has no tree", key);
    }
    // Header validation is repeated before detach, outside all locks.
    ChunkPageOutRefusalReason headerReason = ChunkPageOutRefusalReason::None;
    std::string headerMessage;
    if (!validatePersistedHeaderOutsideLocks(key, expectedPersistedRevision,
                                             &headerReason,
                                             &headerMessage)) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto pit = pendingPageOuts_.find(requestId);
            if (pit != pendingPageOuts_.end())
                pit->second.detachInProgress = false;
        }
        abortPendingPageOut(requestId, headerReason, headerMessage);
        return ChunkResult::fail(ChunkErrorCode::InvalidState, headerMessage,
                                 key);
    }
    // Revalidate mutable ledger state after disk I/O, before acquiring tree lock.
    {
        bool eligible = true;
        ChunkPageOutRefusalReason reason = ChunkPageOutRefusalReason::None;
        std::string message;
        std::lock_guard<std::mutex> lock(mutex_);
        auto pit = pendingPageOuts_.find(requestId);
        if (pit == pendingPageOuts_.end()) return ChunkResult::ok();
        auto it = entries_.find(key);
        if (it == entries_.end()) {
            eligible = false;
            reason = ChunkPageOutRefusalReason::NotRegistered;
            message = "chunk is not registered";
        } else {
            Entry& entry = it->second;
            ChunkResidencyRecord& record = entry.record;
            ChunkLedgerState ledger;
            if (pager_ != nullptr &&
                pager_->queryLedger(key, ledger).success)
                updateLedgerLocked(entry, ledger);
            if (record.generation != expectedGeneration ||
                record.residency != ChunkResidencyState::Unloading ||
                record.pendingPageOutRequestId != requestId) {
                eligible = false;
                reason = ChunkPageOutRefusalReason::StaleGeneration;
                message = "chunk generation changed before detach";
            } else if (record.pinCount != 0u) {
                eligible = false;
                reason = ChunkPageOutRefusalReason::Pinned;
                message = "chunk is pinned";
            } else if (record.activeUsers != 0u) {
                eligible = false;
                reason = ChunkPageOutRefusalReason::ActiveUsers;
                message = "chunk has active users";
            } else if (record.readerCount != 0u) {
                eligible = false;
                reason = ChunkPageOutRefusalReason::ReaderGuard;
                message = "chunk has reader guards";
            } else if (record.saveInFlight ||
                       ledger.saveState == ChunkSaveState::Saving ||
                       ledger.saveState == ChunkSaveState::Queued) {
                eligible = false;
                reason = ChunkPageOutRefusalReason::SavingInFlight;
                message = "chunk save is in flight";
            } else if (record.loadInFlight ||
                       ledger.loadState == ChunkLoadState::Loading ||
                       ledger.loadState == ChunkLoadState::Queued) {
                eligible = false;
                reason = ChunkPageOutRefusalReason::LoadingInFlight;
                message = "chunk load is in flight";
            } else if (record.dirty || ledger.dirty) {
                eligible = false;
                reason = ChunkPageOutRefusalReason::Dirty;
                message = "chunk has unsaved changes";
            } else if (record.persistedRevision != record.currentRevision ||
                       ledger.persistedRevision != ledger.currentRevision) {
                eligible = false;
                reason =
                    ChunkPageOutRefusalReason::PersistedRevisionMismatch;
                message =
                    "persisted revision does not match live revision";
            }
            if (!eligible) pit->second.detachInProgress = false;
        }
        if (!eligible) {
            failureReason = reason;
            failureMessage = message;
            failed = true;
        }
    }
    if (failed) {
        abortPendingPageOut(requestId, failureReason, failureMessage);
        return ChunkResult::fail(ChunkErrorCode::InvalidState, failureMessage,
                                 key);
    }

    OctreeMemoryStats beforeStats;
    OctreeMemoryStats afterStats;
    ChunkOctreeAttachment::Measure removed;
    ChunkResult detachResult;
    std::uint64_t detachWaitNs = 0;
    std::uint64_t detachHoldNs = 0;
    bool finalized = false;
    ChunkExternalConsumerGate* commitGate = nullptr;
    std::uint64_t commitTicket = 0;
    const auto waitStart = std::chrono::steady_clock::now();
    {
        std::unique_lock<std::shared_mutex> treeLock(tree->treeMutex);
        const auto lockAcquired = std::chrono::steady_clock::now();
        detachWaitNs = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                lockAcquired - waitStart)
                .count());
        if (tree->structureGeneration() != expectedTreeGeneration) {
            detachResult = ChunkResult::fail(
                ChunkErrorCode::StaleRevision,
                "tree structure changed before detach", key);
        } else {
            beforeStats = tree->memoryStats();
            detachResult = ChunkOctreeAttachment::detachLocked(
                *tree, key, cubeMin, cubeLength, removed);
        }
        if (detachResult.success) {
            (void)tree->reclaimEmptySlabs();
            afterStats = tree->memoryStats();
            const std::uint64_t releasedAllocator =
                beforeStats.reservedBytes > afterStats.reservedBytes
                    ? beforeStats.reservedBytes - afterStats.reservedBytes
                    : 0u;
            const std::uint64_t releasedPayload =
                beforeStats.payloadReservedBytes >
                        afterStats.payloadReservedBytes
                    ? beforeStats.payloadReservedBytes -
                          afterStats.payloadReservedBytes
                    : 0u;
            const std::uint64_t logicalRemoved = removed.logicalBytes;
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = entries_.find(key);
            auto pit = pendingPageOuts_.find(requestId);
            if (it != entries_.end() && pit != pendingPageOuts_.end() &&
                it->second.record.generation == expectedGeneration &&
                it->second.record.residency == ChunkResidencyState::Unloading &&
                it->second.record.pendingPageOutRequestId == requestId) {
                Entry& entry = it->second;
                finalized = true;
                const bool maintenanceRequested = pit->second.maintenanceRequested;
                commitGate = gate_;
                commitTicket = pit->second.gateTicket;
                pendingPageOuts_.erase(pit);
                pendingPageOutByKey_.erase(key);
                entry.record.residency = ChunkResidencyState::PagedOut;
                entry.record.pendingDetach = false;
                entry.record.logicalResidentBytes = 0;
                entry.record.nodeCount = 0;
                entry.record.childBlockCount = 0;
                entry.record.lastLogicalBytesRemoved = logicalRemoved;
                entry.record.lastAllocatorBytesReleased = releasedAllocator;
                entry.record.lastPayloadBytesReleased = releasedPayload;
                entry.record.generation++;
                entry.record.lastPageOutRefusal =
                    ChunkPageOutRefusalReason::None;
                entry.record.lastMessage.clear();
                entry.record.pendingPageOutRequestId = 0;
                entry.record.pendingPageOutPhase = ChunkPageOutPhase::None;
                entry.record.pendingGateTicket = 0;
                entry.record.pendingPageOutAgeTicks = 0;
                entry.record.pendingGateReason.clear();
                if (entry.regionRegistered && controller_ != nullptr &&
                    config_.registerRegionsWithMemoryController) {
                    (void)controller_->regionResidency().completePageOut(
                        regionIdForKey(key));
                }
                refreshRegionLocked(entry);
                totalLogicalBytesRemoved_ += logicalRemoved;
                totalAllocatorBytesReleased_ += releasedAllocator;
                totalPayloadBytesReleased_ += releasedPayload;
                lastLogicalBytesRemoved_ = logicalRemoved;
                ++pageOutSuccesses_;
                if (maintenanceRequested) ++maintenancePageOuts_;
                event.kind = ChunkLifecycleEvent::Kind::PageOutCompleted;
                event.key = key;
                event.revision = entry.record.currentRevision;
                event.persistedRevision = entry.record.persistedRevision;
                event.generation = entry.record.generation;
                eventReady = true;
            }
        }
        const auto done = std::chrono::steady_clock::now();
        detachHoldNs = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                done - lockAcquired)
                .count());
    }
    treeLockWaitNs_ += detachWaitNs;
    treeLockHoldNs_ += detachHoldNs;
    totalDetachNs_ += detachHoldNs;
    if (!detachResult.success) {
        ChunkPageOutRefusalReason reason =
            ChunkPageOutRefusalReason::ParentAnchorMissing;
        if (detachResult.error.code == ChunkErrorCode::UnsupportedOperation)
            reason = ChunkPageOutRefusalReason::RootOrSkeleton;
        else if (detachResult.error.code == ChunkErrorCode::StaleRevision)
            reason = ChunkPageOutRefusalReason::StaleGeneration;
        else if (detachResult.error.code == ChunkErrorCode::InvalidTopology ||
                 detachResult.error.code == ChunkErrorCode::InternalError)
            reason = ChunkPageOutRefusalReason::InternalError;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto pit = pendingPageOuts_.find(requestId);
            if (pit != pendingPageOuts_.end())
                pit->second.detachInProgress = false;
        }
        abortPendingPageOut(requestId, reason, detachResult.error.message);
        return detachResult;
    }
    if (!finalized) {
        refusal(ChunkPageOutRefusalReason::StaleGeneration, key, nullptr,
                "chunk record changed during detach");
        return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                 "chunk record changed during detach", key);
    }
    ChunkQuiescenceRequest request;
    request.requestId = requestId;
    request.key = key;
    request.generation = expectedGeneration;
    request.treeGeneration = expectedTreeGeneration;
    if (commitGate != nullptr) {
        try {
            commitGate->onPageOutCommitted(commitTicket, request);
        } catch (...) {
        }
    }
    if (eventReady) publishEvent(event);
    return ChunkResult::ok();
}

ChunkResult ChunkResidencyManager::processPageOutRequests(std::size_t maxCount) {
    if (!initialized() || pager_ == nullptr) {
        return ChunkResult::fail(ChunkErrorCode::PagerStopped,
                                 "chunk residency manager is not running");
    }
    {
        std::string blockedReason;
        if (transitionsBlocked(&blockedReason, nullptr)) {
            return ChunkResult::fail(
                ChunkErrorCode::UnsupportedOperation,
                blockedReason.empty() ? "residency transitions are blocked"
                                      : blockedReason);
        }
    }
    if (maxCount == 0) return ChunkResult::ok();
    std::vector<std::uint64_t> ids;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ids.reserve(pendingPageOuts_.size());
        for (const auto& [id, pending] : pendingPageOuts_) {
            (void)pending;
            ids.push_back(id);
            if (ids.size() >= maxCount) break;
        }
    }
    ChunkResult last = ChunkResult::ok();
    for (std::uint64_t requestId : ids) {
        ChunkPageOutPhase phase = ChunkPageOutPhase::None;
        ChunkQuiescenceRequest request;
        std::uint64_t ticket = 0;
        ChunkExternalConsumerGate* gate = nullptr;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto pit = pendingPageOuts_.find(requestId);
            if (pit == pendingPageOuts_.end()) continue;
            phase = pit->second.phase;
            if (phase == ChunkPageOutPhase::Preparing) {
                request.requestId = requestId;
                request.key = pit->second.key;
                request.generation = pit->second.expectedGeneration;
                request.treeGeneration = pit->second.expectedTreeGeneration;
                ticket = pit->second.gateTicket;
                gate = gate_;
                ++pendingPageOutGatePolls_;
                ++tick_;
            }
        }
        if (phase == ChunkPageOutPhase::Preparing) {
            if (gate == nullptr) {
                abortPendingPageOut(
                    requestId,
                    ChunkPageOutRefusalReason::ExternalConsumerGateMissing,
                    "external-consumer gate disappeared while pending");
                continue;
            }
            ChunkQuiescenceStatus status = ChunkQuiescenceStatus::Refused;
            std::string reasonText;
            ChunkPageOutRefusalReason refusalReason =
                ChunkPageOutRefusalReason::None;
            try {
                status = gate->pollPageOut(ticket, request, &reasonText,
                                           &refusalReason);
            } catch (...) {
                status = ChunkQuiescenceStatus::Refused;
                reasonText =
                    "external-consumer gate threw during pollPageOut";
                refusalReason =
                    ChunkPageOutRefusalReason::ExternalConsumerUnavailable;
            }
            bool vanished = false;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                auto pit = pendingPageOuts_.find(requestId);
                if (pit == pendingPageOuts_.end()) {
                    vanished = true;
                } else {
                    pit->second.lastPollTick = tick_;
                    pit->second.lastMessage = reasonText;
                    if (status == ChunkQuiescenceStatus::Pending) {
                        pit->second.phase = ChunkPageOutPhase::Preparing;
                        pit->second.lastReason =
                            ChunkPageOutRefusalReason::
                                ExternalConsumerNotQuiescent;
                    } else if (status == ChunkQuiescenceStatus::Ready) {
                        pit->second.phase = ChunkPageOutPhase::ReadyToDetach;
                        pit->second.lastReason =
                            ChunkPageOutRefusalReason::None;
                        pit->second.detachInProgress = false;
                    } else {
                        pit->second.lastReason =
                            refusalReason !=
                                    ChunkPageOutRefusalReason::None
                                ? refusalReason
                                : ChunkPageOutRefusalReason::
                                      ExternalConsumerNotQuiescent;
                    }
                    auto eit = entries_.find(pit->second.key);
                    if (eit != entries_.end()) {
                        ChunkResidencyRecord& record = eit->second.record;
                        record.pendingPageOutPhase = pit->second.phase;
                        record.pendingGateReason =
                            status == ChunkQuiescenceStatus::Pending
                                ? reasonText
                                : std::string();
                        if (status == ChunkQuiescenceStatus::Pending)
                            record.lastPageOutRefusal =
                                ChunkPageOutRefusalReason::
                                    ExternalConsumerNotQuiescent;
                        refreshRegionLocked(eit->second);
                    }
                }
            }
            if (vanished) continue;
            if (status == ChunkQuiescenceStatus::Pending) continue;
            if (status == ChunkQuiescenceStatus::Refused) {
                if (refusalReason == ChunkPageOutRefusalReason::None)
                    refusalReason =
                        ChunkPageOutRefusalReason::ExternalConsumerNotQuiescent;
                if (reasonText.empty())
                    reasonText = "external consumers not quiescent";
                abortPendingPageOut(requestId, refusalReason, reasonText);
                last = ChunkResult::fail(ChunkErrorCode::InvalidState,
                                         reasonText, request.key);
                continue;
            }
            ChunkResult detached = attemptDetachPending(requestId);
            if (!detached.success) last = detached;
            continue;
        }
        if (phase == ChunkPageOutPhase::ReadyToDetach) {
            ChunkResult detached = attemptDetachPending(requestId);
            if (!detached.success) last = detached;
        }
    }
    (void)last;
    return ChunkResult::ok();
}

ChunkResult ChunkResidencyManager::cancelPageOutRequest(
    std::uint64_t requestId, ChunkPageOutRefusalReason reason,
    const char* message) {
    if (reason == ChunkPageOutRefusalReason::None)
        reason = ChunkPageOutRefusalReason::PageOutCancelled;
    std::string text = message != nullptr ? message : "page-out cancelled";
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto pit = pendingPageOuts_.find(requestId);
        if (pit == pendingPageOuts_.end()) {
            return ChunkResult::fail(ChunkErrorCode::InvalidArgument,
                                     "unknown page-out request", ChunkKey{});
        }
        if (pit->second.detachInProgress) {
            return ChunkResult::fail(
                ChunkErrorCode::InvalidState,
                "page-out request is already detaching", pit->second.key);
        }
    }
    abortPendingPageOut(requestId, reason, text);
    return ChunkResult::ok();
}

ChunkResult ChunkResidencyManager::cancelAllPageOut(
    ChunkPageOutRefusalReason reason, const char* message) {
    if (reason == ChunkPageOutRefusalReason::None)
        reason = ChunkPageOutRefusalReason::PageOutCancelled;
    std::vector<std::uint64_t> ids;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& [id, pending] : pendingPageOuts_) {
            if (!pending.detachInProgress) ids.push_back(id);
        }
    }
    for (std::uint64_t id : ids)
        (void)cancelPageOutRequest(id, reason, message);
    return ChunkResult::ok();
}

bool ChunkResidencyManager::transitionsBlocked(
    std::string* reason, ChunkPageOutRefusalReason* outRefusal) const {
    ChunkExternalConsumerGate* gate = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        gate = gate_;
    }
    if (gate == nullptr) return false;
    try {
        return gate->residencyTransitionsBlocked(reason, outRefusal);
    } catch (...) {
        if (reason != nullptr)
            *reason = "external-consumer gate threw during transition policy";
        if (outRefusal != nullptr)
            *outRefusal = ChunkPageOutRefusalReason::ExternalConsumerUnavailable;
        return true;
    }
}

void ChunkResidencyManager::cancelPendingForTreeBeforeRemoval(
    const Octree* tree, ChunkPageOutRefusalReason reason,
    std::uint64_t* outCount) {
    std::vector<std::uint64_t> ids;
    if (tree == nullptr) return;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& [id, pending] : pendingPageOuts_) {
            if (pending.tree.get() == tree && !pending.detachInProgress)
                ids.push_back(id);
        }
    }
    for (std::uint64_t id : ids) {
        (void)cancelPageOutRequest(id, reason, "tree removed or reset");
        if (reason == ChunkPageOutRefusalReason::PageOutCancelled &&
            outCount != nullptr)
            ++(*outCount);
    }
}

ChunkResult ChunkResidencyManager::pageOut(
    const ChunkKey& key, ChunkPageOutRefusalReason* outReason) {
    if (outReason != nullptr) *outReason = ChunkPageOutRefusalReason::None;
    std::uint64_t requestId = 0;
    ChunkResult started = requestPageOut(key, &requestId);
    if (!started.success) {
        if (outReason != nullptr) {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = entries_.find(key);
            if (it != entries_.end() &&
                it->second.record.lastPageOutRefusal !=
                    ChunkPageOutRefusalReason::None)
                *outReason = it->second.record.lastPageOutRefusal;
        }
        return started;
    }
    ChunkPageOutRefusalReason beforeReason = ChunkPageOutRefusalReason::None;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = entries_.find(key);
        if (it != entries_.end())
            beforeReason = it->second.record.lastPageOutRefusal;
    }
    (void)beforeReason;
    ChunkPageOutPhase phase = ChunkPageOutPhase::None;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto pit = pendingPageOuts_.find(requestId);
        if (pit != pendingPageOuts_.end()) phase = pit->second.phase;
    }
    if (phase == ChunkPageOutPhase::Preparing) {
        // Check whether the provider returned Pending (last reason non-None
        // while request still exists) or Ready (will be processed).
        bool pendingGate = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto pit = pendingPageOuts_.find(requestId);
            if (pit != pendingPageOuts_.end() &&
                pit->second.lastReason != ChunkPageOutRefusalReason::None)
                pendingGate = true;
        }
        if (pendingGate) {
            if (outReason != nullptr)
                *outReason = ChunkPageOutRefusalReason::None;
            return ChunkResult::fail(ChunkErrorCode::Deferred,
                                     "page-out request is pending provider quiescence",
                                     key);
        }
    }
    ChunkResult processed = processPageOutRequests(1);
    if (outReason != nullptr) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = entries_.find(key);
        if (it != entries_.end()) {
            if (it->second.record.residency == ChunkResidencyState::PagedOut)
                *outReason = ChunkPageOutRefusalReason::None;
            else if (it->second.record.lastPageOutRefusal !=
                     ChunkPageOutRefusalReason::None)
                *outReason = it->second.record.lastPageOutRefusal;
        }
    }
    if (!processed.success) return processed;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = entries_.find(key);
        if (it != entries_.end() &&
            it->second.record.residency == ChunkResidencyState::PagedOut)
            return ChunkResult::ok();
        auto pit = pendingPageOuts_.find(requestId);
        if (pit != pendingPageOuts_.end() &&
            pit->second.phase == ChunkPageOutPhase::ReadyToDetach)
            return ChunkResult::fail(ChunkErrorCode::Deferred,
                                     "page-out request is ready but not detached",
                                     key);
    }
    ChunkPageOutRefusalReason reason = ChunkPageOutRefusalReason::None;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = entries_.find(key);
        if (it != entries_.end()) reason = it->second.record.lastPageOutRefusal;
    }
    if (reason == ChunkPageOutRefusalReason::None)
        reason = ChunkPageOutRefusalReason::InternalError;
    if (outReason != nullptr) *outReason = reason;
    return ChunkResult::fail(ChunkErrorCode::InvalidState,
                             "page-out did not complete", key);
}

ChunkResult ChunkResidencyManager::processCompletions(std::size_t maxCount) {
    if (!initialized() || pager_ == nullptr) {
        return ChunkResult::fail(ChunkErrorCode::PagerStopped,
                                 "chunk residency manager is not running");
    }
    {
        std::string blockedReason;
        if (transitionsBlocked(&blockedReason, nullptr)) {
            return ChunkResult::fail(
                ChunkErrorCode::UnsupportedOperation,
                blockedReason.empty() ? "residency transitions are blocked"
                                      : blockedReason);
        }
    }
    std::vector<ChunkSaveCompletion> saves =
        pager_->pollSaveCompletions(maxCount);
    for (const ChunkSaveCompletion& completion : saves) {
        ChunkLifecycleEvent event;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = entries_.find(completion.key);
            if (it == entries_.end()) continue;
            Entry& entry = it->second;
            entry.record.saveInFlight = false;
            ChunkLedgerState ledger;
            if (pager_->queryLedger(completion.key, ledger).success)
                updateLedgerLocked(entry, ledger);
            if (completion.success) {
                entry.record.hasPersistedFile = true;
                entry.record.persistedRevision =
                    std::max(entry.record.persistedRevision,
                             completion.persistedRevision);
                entry.record.persistedKind = completion.kind;
                entry.record.representation = representationFor(completion.kind);
                entry.record.persistedLosslessExact =
                    exactOctreeKind(completion.kind);
                entry.record.fileBytes = completion.fileBytes;
                entry.record.fileCrc32 = completion.payloadCrc32;
                entry.record.lastSaveError = ChunkError::success();
                ++savesCompleted_;
                if (completion.stale) {
                    ++savesStale_;
                    ++revisionMismatches_;
                }
                entry.record.dirty =
                    entry.record.currentRevision > entry.record.persistedRevision;
                entry.record.durability =
                    entry.record.dirty ? ChunkDurabilityState::Dirty
                                       : ChunkDurabilityState::CleanPersisted;
                event.kind = completion.stale
                                 ? ChunkLifecycleEvent::Kind::Dirty
                                 : ChunkLifecycleEvent::Kind::Saved;
            } else {
                ++savesFailed_;
                entry.record.lastSaveError = completion.error;
                if (completion.cancelled)
                    entry.record.durability =
                        entry.record.dirty ? ChunkDurabilityState::Dirty
                                           : entry.record.durability;
                event.kind = ChunkLifecycleEvent::Kind::SaveFailed;
                event.error = completion.error;
            }
            event.key = completion.key;
            event.revision = entry.record.currentRevision;
            event.persistedRevision = entry.record.persistedRevision;
            event.generation = entry.record.generation;
            refreshRegionLocked(entry);
        }
        publishEvent(event);
    }

    std::vector<ChunkLoadCompletion> loads =
        pager_->pollLoadCompletions(maxCount);
    for (const ChunkLoadCompletion& completion : loads) {
        std::shared_ptr<Octree> tree;
        glm::vec3 cubeMin{0.0f};
        float cubeLength = 0.0f;
        std::uint64_t expectedGeneration = 0;
        bool beganAttach = false;
        ChunkLifecycleEvent event;
        event.key = completion.key;

        // Handle load failures/cancellations and validate successful snapshots
        // under the metadata lock; never acquire treeMutex here.
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = entries_.find(completion.key);
            if (it == entries_.end()) continue;
            Entry& entry = it->second;
            if (entry.record.residency != ChunkResidencyState::Loading) {
                // Cancelled/reset before completion arrived; drop the snapshot.
                continue;
            }
            expectedGeneration = entry.record.generation;
            tree = entry.record.tree;
            cubeMin = entry.record.cubeMin;
            cubeLength = entry.record.cubeLength;
            if (!completion.success) {
                entry.record.loadInFlight = false;
                entry.record.pendingAttach = false;
                entry.record.pagerLoadTicket = 0;
                entry.record.pendingLoadTicket = 0;
                entry.record.pendingLoadWaiters = 0;
                for (auto ticketIt = loadTickets_.begin();
                     ticketIt != loadTickets_.end();) {
                    if (ticketIt->second.key == completion.key)
                        ticketIt = loadTickets_.erase(ticketIt);
                    else
                        ++ticketIt;
                }
                entry.record.lastLoadError = completion.error;
                bool failedPermanent = false;
                if (completion.cancelled) {
                    ++pageInCancelled_;
                } else {
                    ++pageInFailures_;
                    const ChunkErrorCode code = completion.error.code;
                    if (code == ChunkErrorCode::IoOpenFailed) {
                        ++missingFiles_;
                        ++failedFiles_;
                        failedPermanent = true;
                    } else if (
                        code == ChunkErrorCode::HeaderTruncated ||
                        code == ChunkErrorCode::PayloadCorrupt ||
                        code == ChunkErrorCode::PayloadTruncated ||
                        code == ChunkErrorCode::PayloadChecksumMismatch ||
                        code == ChunkErrorCode::InvalidSnapshot ||
                        code == ChunkErrorCode::InvalidTopology ||
                        code == ChunkErrorCode::HeaderInvalid ||
                        code == ChunkErrorCode::HeaderChecksumMismatch ||
                        code == ChunkErrorCode::SizeMismatch ||
                        code == ChunkErrorCode::CompressionError ||
                        code == ChunkErrorCode::DecompressionError) {
                        ++corruptFiles_;
                        ++failedFiles_;
                        failedPermanent = true;
                    }
                }
                entry.record.residency = failedPermanent
                                             ? ChunkResidencyState::Failed
                                             : ChunkResidencyState::PagedOut;
                if (entry.regionRegistered && controller_ != nullptr &&
                    config_.registerRegionsWithMemoryController) {
                    controller_->regionResidency().abortPageIn(
                        regionIdForKey(completion.key), failedPermanent);
                }
                refreshRegionLocked(entry);
                event.kind = ChunkLifecycleEvent::Kind::PageInFailed;
                event.revision = entry.record.currentRevision;
                event.persistedRevision = entry.record.persistedRevision;
                event.generation = entry.record.generation;
                event.error = completion.error;
                event.message = completion.error.message;
            } else {
                const ChunkSnapshot& snapshot = completion.snapshot;
                std::string validationMessage;
                bool valid = true;
                if (!(snapshot.key == completion.key)) {
                    validationMessage = "loaded snapshot key mismatch";
                    valid = false;
                } else if (completion.kind != ChunkPayloadKind::OctreeGzip ||
                           snapshot.payloadKind !=
                               ChunkPayloadKind::OctreeGzip ||
                           snapshot.payloadVersion != 1u) {
                    validationMessage =
                        "persisted representation is not exact octree";
                    ++corruptFiles_;
                    valid = false;
                } else if (
                    std::bit_cast<std::uint32_t>(snapshot.cubeMin.x) !=
                        std::bit_cast<std::uint32_t>(entry.record.cubeMin.x) ||
                    std::bit_cast<std::uint32_t>(snapshot.cubeMin.y) !=
                        std::bit_cast<std::uint32_t>(entry.record.cubeMin.y) ||
                    std::bit_cast<std::uint32_t>(snapshot.cubeMin.z) !=
                        std::bit_cast<std::uint32_t>(entry.record.cubeMin.z) ||
                    std::bit_cast<std::uint32_t>(snapshot.cubeLength) !=
                        std::bit_cast<std::uint32_t>(entry.record.cubeLength)) {
                    validationMessage = "loaded snapshot bounds mismatch";
                    valid = false;
                } else if (entry.record.persistedRevision > 0u &&
                           snapshot.revision !=
                               entry.record.persistedRevision) {
                    validationMessage = "loaded snapshot revision mismatch";
                    ++revisionMismatches_;
                    valid = false;
                } else if (!snapshot.validate().ok()) {
                    validationMessage = "loaded snapshot validation failed";
                    ++corruptFiles_;
                    valid = false;
                } else if (snapshot.nodes.empty()) {
                    validationMessage = "loaded snapshot has no nodes";
                    valid = false;
                }
                if (!valid) {
                    entry.record.loadInFlight = false;
                    entry.record.pendingAttach = false;
                    entry.record.pagerLoadTicket = 0;
                    entry.record.pendingLoadTicket = 0;
                    entry.record.pendingLoadWaiters = 0;
                    entry.record.residency = ChunkResidencyState::Failed;
                    entry.record.lastLoadError = ChunkError::failure(
                        ChunkErrorCode::InvalidSnapshot, validationMessage,
                        completion.key, completion.revision);
                    entry.record.lastMessage = validationMessage;
                    ++pageInFailures_;
                    for (auto ticketIt = loadTickets_.begin();
                         ticketIt != loadTickets_.end();) {
                        if (ticketIt->second.key == completion.key)
                            ticketIt = loadTickets_.erase(ticketIt);
                        else
                            ++ticketIt;
                    }
                    if (entry.regionRegistered && controller_ != nullptr &&
                        config_.registerRegionsWithMemoryController) {
                        controller_->regionResidency().abortPageIn(
                            regionIdForKey(completion.key), true);
                    }
                    refreshRegionLocked(entry);
                    event.kind = ChunkLifecycleEvent::Kind::PageInFailed;
                    event.revision = entry.record.currentRevision;
                    event.persistedRevision = entry.record.persistedRevision;
                    event.generation = entry.record.generation;
                    event.error = entry.record.lastLoadError;
                    event.message = validationMessage;
                } else {
                    entry.record.pendingAttach = true;
                    beganAttach = true;
                }
            }
        }
        if (!beganAttach) {
            if (event.kind == ChunkLifecycleEvent::Kind::PageInFailed)
                publishEvent(event);
            continue;
        }
        if (!tree) {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = entries_.find(completion.key);
            if (it != entries_.end()) {
                Entry& entry = it->second;
                entry.record.pendingAttach = false;
                entry.record.loadInFlight = false;
                entry.record.residency = ChunkResidencyState::Failed;
                entry.record.lastLoadError = ChunkError::failure(
                    ChunkErrorCode::InvalidState, "chunk tree is unavailable",
                    completion.key, completion.revision);
            }
            continue;
        }

        // Transactional attach under exclusive Octree::treeMutex. The manager
        // metadata mutex is NOT held while acquiring treeMutex.
        ChunkOctreeAttachment::Measure attached;
        ChunkResult attachResult;
        std::uint64_t attachWaitNs = 0;
        std::uint64_t attachHoldNs = 0;
        const auto waitStart = std::chrono::steady_clock::now();
        {
            std::unique_lock<std::shared_mutex> treeLock(tree->treeMutex);
            const auto lockAcquired = std::chrono::steady_clock::now();
            attachWaitNs = static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    lockAcquired - waitStart)
                    .count());
            attachResult = ChunkOctreeAttachment::attachLocked(
                *tree, completion.key, cubeMin, cubeLength, completion.snapshot,
                attached);
            const auto done = std::chrono::steady_clock::now();
            attachHoldNs = static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    done - lockAcquired)
                    .count());
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            treeLockWaitNs_ += attachWaitNs;
            treeLockHoldNs_ += attachHoldNs;
            totalAttachNs_ += attachHoldNs;
            auto it = entries_.find(completion.key);
            if (it == entries_.end()) continue;
            Entry& entry = it->second;
            if (entry.record.generation != expectedGeneration) continue;
            entry.record.pendingAttach = false;
            entry.record.loadInFlight = false;
            entry.record.pagerLoadTicket = 0;
            entry.record.pendingLoadTicket = 0;
            entry.record.pendingLoadWaiters = 0;
            for (auto ticketIt = loadTickets_.begin();
                 ticketIt != loadTickets_.end();) {
                if (ticketIt->second.key == completion.key)
                    ticketIt = loadTickets_.erase(ticketIt);
                else
                    ++ticketIt;
            }
            if (!attachResult.success) {
                ++pageInFailures_;
                entry.record.lastLoadError = attachResult.error;
                entry.record.lastMessage = attachResult.error.message;
                const bool retryable =
                    attachResult.error.code ==
                    ChunkErrorCode::MemoryBudgetUnavailable;
                entry.record.residency =
                    retryable ? ChunkResidencyState::PagedOut
                              : ChunkResidencyState::Failed;
                if (entry.regionRegistered && controller_ != nullptr &&
                    config_.registerRegionsWithMemoryController) {
                    controller_->regionResidency().abortPageIn(
                        regionIdForKey(completion.key), !retryable);
                }
                refreshRegionLocked(entry);
                event.kind = ChunkLifecycleEvent::Kind::PageInFailed;
                event.revision = entry.record.currentRevision;
                event.persistedRevision = entry.record.persistedRevision;
                event.generation = entry.record.generation;
                event.error = attachResult.error;
                event.message = attachResult.error.message;
            } else {
                ChunkLedgerState ledger;
                if (pager_->queryLedger(completion.key, ledger).success)
                    updateLedgerLocked(entry, ledger);
                entry.record.residency = ChunkResidencyState::Resident;
                entry.record.persistedRevision =
                    std::max(entry.record.persistedRevision,
                             completion.revision);
                entry.record.currentRevision =
                    std::max(entry.record.currentRevision,
                             completion.revision);
                entry.record.persistedKind = completion.kind;
                entry.record.representation =
                    representationFor(completion.kind);
                entry.record.persistedLosslessExact =
                    exactOctreeKind(completion.kind);
                entry.record.hasPersistedFile = true;
                entry.record.fileBytes = completion.fileBytes;
                entry.record.fileCrc32 = completion.payloadCrc32;
                entry.record.dirty =
                    entry.record.currentRevision >
                    entry.record.persistedRevision;
                entry.record.durability =
                    entry.record.dirty ? ChunkDurabilityState::Dirty
                                       : ChunkDurabilityState::CleanPersisted;
                entry.record.nodeCount = attached.nodes;
                entry.record.childBlockCount = attached.childBlocks;
                entry.record.logicalResidentBytes = attached.logicalBytes;
                entry.record.generation++;
                entry.record.lastLoadError = ChunkError::success();
                entry.record.lastMessage.clear();
                ++pageInSuccesses_;
                if (!entry.sourceRegistered) {
                    ChunkResult sourceResult = pager_->registerSource(
                        ChunkSource::octree(entry.record.key, tree, cubeMin,
                                            cubeLength));
                    entry.sourceRegistered = sourceResult.success;
                }
                if (entry.regionRegistered && controller_ != nullptr &&
                    config_.registerRegionsWithMemoryController) {
                    (void)controller_->regionResidency().completePageIn(
                        regionIdForKey(completion.key),
                        entry.record.logicalResidentBytes);
                }
                refreshRegionLocked(entry);
                event.kind = ChunkLifecycleEvent::Kind::PageInCompleted;
                event.revision = entry.record.currentRevision;
                event.persistedRevision = entry.record.persistedRevision;
                event.generation = entry.record.generation;
            }
        }
        publishEvent(event);
    }
    return ChunkResult::ok();
}

ChunkResult ChunkResidencyManager::maintenance() {
    if (!initialized() || pager_ == nullptr) {
        return ChunkResult::fail(ChunkErrorCode::PagerStopped,
                                 "chunk residency manager is not running");
    }
    {
        std::string blockedReason;
        if (transitionsBlocked(&blockedReason, nullptr)) {
            // Served-scene policy: explicit no-op maintenance must not attach
            // or detach chunks or touch the pager while SceneServer serves the
            // local scene.
            return ChunkResult::ok();
        }
    }
    if (controller_ != nullptr && config_.enablePressurePolicy)
        controller_->updatePressure(false);
    ChunkResult result = processCompletions();
    if (!result.success) return result;
    (void)processPageOutRequests(config_.maxChunksPagedOutPerMaintenance);
    ++maintenanceRuns_;

    MemoryPressureLevel level = MemoryPressureLevel::Normal;
    if (controller_ != nullptr)
        level = controller_->pressureLevel();

    struct Candidate {
        ChunkKey key;
        float distance = 0.0f;
        std::uint64_t lastUse = 0;
        float regen = 1.0f;
        ChunkPriority deferredPriority = ChunkPriority::Normal;
        bool deferredLoad = false;
    };
    std::vector<Candidate> dirtyCandidates;
    std::vector<Candidate> pageOutCandidates;
    std::vector<Candidate> deferredLoads;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& [key, entry] : entries_) {
            if (pager_ != nullptr) {
                ChunkLedgerState ledger;
                if (pager_->queryLedger(key, ledger).success)
                    updateLedgerLocked(entry, ledger);
            }
            const ChunkResidencyRecord& record = entry.record;
            Candidate candidate;
            candidate.key = key;
            candidate.distance = record.cameraDistance;
            candidate.lastUse = record.lastUseTick;
            candidate.regen = record.regenerationCost;
            candidate.deferredPriority = record.deferredLoadPriority;
            candidate.deferredLoad = record.deferredLoad;
            if (record.residency == ChunkResidencyState::Resident &&
                (record.dirty ||
                 record.durability == ChunkDurabilityState::Dirty) &&
                !record.saveInFlight && entry.sourceRegistered) {
                dirtyCandidates.push_back(candidate);
            }
            const bool allowDistance =
                record.cameraDistance >= config_.pageOutDistance &&
                config_.pageOutDistance > 0.0f;
            if (config_.enablePressurePolicy &&
                (level >= MemoryPressureLevel::Elevated || allowDistance) &&
                record.residency == ChunkResidencyState::Resident &&
                !record.dirty &&
                record.persistedLosslessExact &&
                record.hasPersistedFile &&
                record.persistedRevision == record.currentRevision &&
                record.pinCount == 0u && record.activeUsers == 0u &&
                record.readerCount == 0u) {
                pageOutCandidates.push_back(candidate);
            }
            if (record.deferredLoad &&
                (record.residency == ChunkResidencyState::PagedOut ||
                 record.residency == ChunkResidencyState::Failed)) {
                deferredLoads.push_back(candidate);
            }
        }
    }
    const auto less = [](const Candidate& a, const Candidate& b) {
        if (a.distance != b.distance) return a.distance > b.distance;
        if (a.lastUse != b.lastUse) return a.lastUse < b.lastUse;
        if (a.regen != b.regen) return a.regen < b.regen;
        return a.key < b.key;
    };
    std::sort(dirtyCandidates.begin(), dirtyCandidates.end(), less);
    std::sort(pageOutCandidates.begin(), pageOutCandidates.end(), less);
    std::sort(deferredLoads.begin(), deferredLoads.end(), less);

    if (config_.enablePressurePolicy &&
        (level >= MemoryPressureLevel::Elevated ||
         config_.pageOutDistance > 0.0f)) {
        std::uint32_t saved = 0;
        for (const Candidate& candidate : dirtyCandidates) {
            if (saved >= config_.maxChunksSavedPerMaintenance) break;
            ChunkPriority priority = ChunkPriority::Normal;
            if (level == MemoryPressureLevel::Critical)
                priority = ChunkPriority::Critical;
            else if (level == MemoryPressureLevel::High)
                priority = ChunkPriority::High;
            else if (level == MemoryPressureLevel::Elevated)
                priority = ChunkPriority::Normal;
            if (requestSave(candidate.key, priority).success) {
                ++saved;
                ++maintenanceSavesRequested_;
            }
        }
        std::uint32_t pagedOut = 0;
        for (const Candidate& candidate : pageOutCandidates) {
            if (pagedOut >= config_.maxChunksPagedOutPerMaintenance) break;
            std::uint64_t requestId = 0;
            if (!requestPageOut(candidate.key, &requestId).success) continue;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                auto pit = pendingPageOuts_.find(requestId);
                if (pit != pendingPageOuts_.end())
                    pit->second.maintenanceRequested = true;
            }
            (void)processPageOutRequests(1);
            ChunkResidencyRecord rec;
            if (record(candidate.key, rec) &&
                rec.residency == ChunkResidencyState::PagedOut) {
                ++pagedOut;
            }
        }
    }
    for (const Candidate& candidate : deferredLoads) {
        const bool suppressed =
            controller_ != nullptr &&
            ((level >= MemoryPressureLevel::High &&
              candidate.deferredPriority <= ChunkPriority::Prefetch) ||
             (level >= MemoryPressureLevel::Critical &&
              candidate.deferredPriority < ChunkPriority::High));
        if (suppressed) continue;
        if (requestPageIn(candidate.key, candidate.deferredPriority).success) {
            ++maintenanceDeferredLoads_;
        }
    }
    return ChunkResult::ok();
}

bool ChunkResidencyManager::record(const ChunkKey& key,
                                   ChunkResidencyRecord& out) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(key);
    if (it == entries_.end()) return false;
    out = it->second.record;
    return true;
}

std::vector<ChunkResidencyRecord> ChunkResidencyManager::records() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<ChunkResidencyRecord> out;
    out.reserve(entries_.size());
    for (const auto& [key, entry] : entries_) {
        (void)key;
        out.push_back(entry.record);
    }
    return out;
}

ChunkResidencyDiagnostics ChunkResidencyManager::diagnostics() const {
    std::lock_guard<std::mutex> lock(mutex_);
    ChunkResidencyDiagnostics diag;
    for (const auto& [key, entry] : entries_) {
        (void)key;
        const ChunkResidencyRecord& record = entry.record;
        ++diag.registeredChunks;
        switch (record.residency) {
            case ChunkResidencyState::Resident: ++diag.residentChunks; break;
            case ChunkResidencyState::Unloading: ++diag.unloadingChunks; break;
            case ChunkResidencyState::PagedOut: ++diag.pagedOutChunks; break;
            case ChunkResidencyState::Loading: ++diag.loadingChunks; break;
            case ChunkResidencyState::Failed: ++diag.failedChunks; break;
        }
        if (record.dirty) ++diag.dirtyChunks;
        if (record.durability == ChunkDurabilityState::Saving)
            ++diag.savingChunks;
        if (record.durability == ChunkDurabilityState::CleanPersisted)
            ++diag.cleanPersistedChunks;
        diag.pinCount += record.pinCount;
        diag.activeUsers += record.activeUsers;
        diag.readerGuards += record.readerCount;
        if (record.residency == ChunkResidencyState::Resident)
            diag.logicalResidentBytes += record.logicalResidentBytes;
    }
    if (pager_ != nullptr) {
        const ChunkPagerDiagnostics pd = pager_->diagnostics();
        diag.queuedSaveJobs = pd.queuedSaveJobs;
        diag.activeSaveJobs = pd.activeSaveJobs;
        diag.queuedLoadJobs = pd.queuedLoadJobs;
        diag.activeLoadJobs = pd.activeLoadJobs;
        diag.savesRequested = savesRequested_;
        diag.savesCompleted = savesCompleted_;
        diag.savesFailed = savesFailed_;
        diag.savesStale = savesStale_;
        diag.task27ScratchAdmissionFailures = pd.scratchAdmissionFailures;
        diag.task27TransientReservedBytes = pd.scratchReservedBytes;
    }
    diag.revisionMismatches = revisionMismatches_;
    diag.pageOutAttempts = pageOutAttempts_;
    diag.pageOutSuccesses = pageOutSuccesses_;
    diag.pendingPageOutRequests = pendingPageOuts_.size();
    for (const auto& [id, pending] : pendingPageOuts_) {
        (void)id;
        if (pending.phase == ChunkPageOutPhase::Preparing)
            ++diag.pendingPageOutPreparing;
        else if (pending.phase == ChunkPageOutPhase::ReadyToDetach)
            ++diag.pendingPageOutReadyToDetach;
    }
    diag.pendingPageOutAborts = pendingPageOutAborts_;
    diag.pendingPageOutResetCancellations =
        pendingPageOutResetCancellations_;
    diag.pendingPageOutShutdownCancellations =
        pendingPageOutShutdownCancellations_;
    diag.pendingPageOutUnregisterCancellations =
        pendingPageOutUnregisterCancellations_;
    diag.pendingPageOutGatePolls = pendingPageOutGatePolls_;
    for (std::size_t i = 0; i < diag.pageOutRefusalsByReason.size(); ++i)
        diag.pageOutRefusalsByReason[i] =
            pageOutRefusals_[i].load(std::memory_order_relaxed);
    diag.pageInRequests = pageInRequests_;
    diag.pageInCoalesced = pageInCoalesced_;
    diag.pageInSuccesses = pageInSuccesses_;
    diag.pageInFailures = pageInFailures_;
    diag.pageInCancelled = pageInCancelled_;
    diag.pageInSuppressed = pageInSuppressed_;
    diag.lastLogicalBytesRemoved = lastLogicalBytesRemoved_;
    diag.totalLogicalBytesRemoved = totalLogicalBytesRemoved_;
    diag.totalAllocatorBytesReleased = totalAllocatorBytesReleased_;
    diag.totalPayloadBytesReleased = totalPayloadBytesReleased_;
    diag.failedFileCount = failedFiles_;
    diag.missingFileCount = missingFiles_;
    diag.corruptFileCount = corruptFiles_;
    diag.maintenanceRuns = maintenanceRuns_;
    diag.maintenanceSavesRequested = maintenanceSavesRequested_;
    diag.maintenancePageOuts = maintenancePageOuts_;
    diag.maintenanceDeferredLoads = maintenanceDeferredLoads_;
    diag.treeLockWaitNanoseconds = treeLockWaitNs_;
    diag.treeLockHoldNanoseconds = treeLockHoldNs_;
    diag.totalAttachNanoseconds = totalAttachNs_;
    diag.totalDetachNanoseconds = totalDetachNs_;
    if (controller_ != nullptr) {
        const MemoryAccountingSnapshot snapshot = controller_->snapshot();
        diag.task27PendingAdmissionBytes = snapshot.pendingAdmissionBytes;
        diag.pressureLevel = static_cast<std::uint64_t>(
            controller_->pressureLevel());
    }
    return diag;
}
