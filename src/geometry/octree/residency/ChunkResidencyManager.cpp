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

ChunkResult ChunkResidencyManager::pageOut(
    const ChunkKey& key, ChunkPageOutRefusalReason* outReason) {
    if (outReason != nullptr) *outReason = ChunkPageOutRefusalReason::None;
    std::shared_ptr<Octree> tree;
    glm::vec3 cubeMin{0.0f};
    float cubeLength = 0.0f;
    std::uint64_t expectedGeneration = 0;
    std::uint64_t expectedTreeGeneration = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = entries_.find(key);
        if (it == entries_.end()) {
            refusal(ChunkPageOutRefusalReason::NotRegistered, key, outReason,
                    "chunk is not registered");
            return ChunkResult::fail(ChunkErrorCode::UnknownSource,
                                     "chunk key is not registered", key);
        }
        Entry& entry = it->second;
        tree = entry.record.tree;
        cubeMin = entry.record.cubeMin;
        cubeLength = entry.record.cubeLength;
        expectedGeneration = entry.record.generation;
    }
    if (!tree) {
        std::lock_guard<std::mutex> lock(mutex_);
        refusal(ChunkPageOutRefusalReason::TreeUnavailable, key, outReason,
                "chunk has no tree");
        return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                 "chunk has no tree", key);
    }
    // Root/skeleton pre-check without holding the metadata mutex.
    {
        ChunkOctreeAttachment::Measure measure;
        bool exists = false;
        bool isRoot = false;
        std::shared_lock<std::shared_mutex> treeLock(tree->treeMutex);
        ChunkResult probe = ChunkOctreeAttachment::probe(
            *tree, key, cubeMin, cubeLength, exists, isRoot, measure);
        if (probe.success && isRoot) {
            std::lock_guard<std::mutex> lock(mutex_);
            refusal(ChunkPageOutRefusalReason::RootOrSkeleton, key, outReason,
                    "root/skeleton chunk cannot be detached");
            return ChunkResult::fail(ChunkErrorCode::UnsupportedOperation,
                                     "root/skeleton chunk cannot be detached",
                                     key);
        }
    }

    // Atomic transition reservation under metadata lock.
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = entries_.find(key);
        if (it == entries_.end()) {
            refusal(ChunkPageOutRefusalReason::NotRegistered, key, outReason,
                    "chunk is not registered");
            return ChunkResult::fail(ChunkErrorCode::UnknownSource,
                                     "chunk key is not registered", key);
        }
        Entry& entry = it->second;
        ChunkResidencyRecord& record = entry.record;
        if (record.generation != expectedGeneration) {
            refusal(ChunkPageOutRefusalReason::StaleGeneration, key, outReason,
                    "chunk generation changed");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk generation changed", key);
        }
        if (record.residency == ChunkResidencyState::Unloading) {
            refusal(ChunkPageOutRefusalReason::Unloading, key, outReason,
                    "chunk is already unloading");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk is already unloading", key);
        }
        if (record.residency == ChunkResidencyState::Loading) {
            refusal(ChunkPageOutRefusalReason::LoadingInFlight, key, outReason,
                    "chunk is loading");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk is loading", key);
        }
        if (record.residency != ChunkResidencyState::Resident) {
            refusal(ChunkPageOutRefusalReason::NotResident, key, outReason,
                    "chunk is not resident");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk is not resident", key);
        }
        if (pager_ == nullptr) {
            refusal(ChunkPageOutRefusalReason::TreeUnavailable, key, outReason,
                    "no pager");
            return ChunkResult::fail(ChunkErrorCode::UnsupportedOperation,
                                     "chunk residency manager has no pager",
                                     key);
        }
        ChunkLedgerState ledger;
        if (pager_->queryLedger(key, ledger).success)
            updateLedgerLocked(entry, ledger);
        if (record.pinCount != 0u) {
            refusal(ChunkPageOutRefusalReason::Pinned, key, outReason,
                    "chunk is pinned");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk is pinned", key);
        }
        if (record.activeUsers != 0u) {
            refusal(ChunkPageOutRefusalReason::ActiveUsers, key, outReason,
                    "chunk has active users");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk has active users", key);
        }
        if (record.readerCount != 0u) {
            refusal(ChunkPageOutRefusalReason::ReaderGuard, key, outReason,
                    "chunk has reader guards");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk has reader guards", key);
        }
        if (record.saveInFlight ||
            ledger.saveState == ChunkSaveState::Saving ||
            ledger.saveState == ChunkSaveState::Queued) {
            refusal(ChunkPageOutRefusalReason::SavingInFlight, key, outReason,
                    "chunk save is in flight");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk save is in flight", key);
        }
        if (record.loadInFlight ||
            ledger.loadState == ChunkLoadState::Loading ||
            ledger.loadState == ChunkLoadState::Queued ||
            !loadTickets_.empty()) {
            bool keyHasTicket = false;
            for (const auto& [ticketId, info] : loadTickets_) {
                (void)ticketId;
                if (info.key == key) {
                    keyHasTicket = true;
                    break;
                }
            }
            if (record.loadInFlight ||
                ledger.loadState == ChunkLoadState::Loading ||
                ledger.loadState == ChunkLoadState::Queued || keyHasTicket) {
                refusal(ChunkPageOutRefusalReason::LoadingInFlight, key,
                        outReason, "chunk load is in flight");
                return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                         "chunk load is in flight", key);
            }
        }
        if (record.representation != ChunkRepresentationKind::ExactOctree ||
            !record.persistedLosslessExact) {
            refusal(ChunkPageOutRefusalReason::RepresentationNotExact, key,
                    outReason, "persisted representation is not exact octree");
            return ChunkResult::fail(ChunkErrorCode::UnsupportedOperation,
                                     "persisted representation is not exact octree",
                                     key);
        }
        if (!record.hasPersistedFile || !ledger.hasPersistedFile ||
            record.persistedRevision == 0u) {
            refusal(ChunkPageOutRefusalReason::NotPersisted, key, outReason,
                    "chunk has no durable persisted file");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk has no durable persisted file",
                                     key);
        }
        if (record.dirty || ledger.dirty) {
            refusal(ChunkPageOutRefusalReason::Dirty, key, outReason,
                    "chunk has unsaved changes");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk has unsaved changes", key);
        }
        if (record.persistedRevision != record.currentRevision ||
            ledger.persistedRevision != ledger.currentRevision) {
            refusal(ChunkPageOutRefusalReason::PersistedRevisionMismatch, key,
                    outReason, "persisted revision does not match live revision");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "persisted revision does not match live revision",
                                     key);
        }
        // Validate that the durable file still exists and matches the ledger
        // metadata before detaching the only resident copy.
        {
            ChunkFileHeader header;
            ChunkResult headerResult = store_->readChunkHeader(key, header);
            if (!headerResult.success) {
                refusal(ChunkPageOutRefusalReason::NotPersisted, key, outReason,
                        "persisted chunk file is missing or unreadable");
                return ChunkResult::fail(
                    ChunkErrorCode::InvalidState,
                    "persisted chunk file is missing or unreadable", key);
            }
            if (header.spec().chunkRevision != record.persistedRevision) {
                refusal(ChunkPageOutRefusalReason::PersistedRevisionMismatch,
                        key, outReason,
                        "persisted file revision differs from ledger");
                return ChunkResult::fail(
                    ChunkErrorCode::InvalidState,
                    "persisted file revision differs from ledger", key);
            }
            if (!exactOctreeKind(header.spec().payloadKind)) {
                refusal(ChunkPageOutRefusalReason::RepresentationNotExact, key,
                        outReason,
                        "persisted file representation is not exact octree");
                return ChunkResult::fail(
                    ChunkErrorCode::UnsupportedOperation,
                    "persisted file representation is not exact octree", key);
            }
        }
        if (gate_ == nullptr) {
            refusal(ChunkPageOutRefusalReason::ExternalConsumerGateMissing, key,
                    outReason, "no external-consumer quiescence gate registered");
            return ChunkResult::fail(ChunkErrorCode::UnsupportedOperation,
                                     "no external-consumer quiescence gate registered",
                                     key);
        }
        record.residency = ChunkResidencyState::Unloading;
        record.pendingDetach = true;
        expectedGeneration = record.generation;
        expectedTreeGeneration =
            record.tree ? record.tree->structureGeneration() : 0u;
        ++pageOutAttempts_;
        if (entry.regionRegistered && controller_ != nullptr &&
            config_.registerRegionsWithMemoryController) {
            (void)controller_->regionResidency().beginPageOut(
                regionIdForKey(key));
        }
        refreshRegionLocked(entry);
        tree = record.tree;
        cubeMin = record.cubeMin;
        cubeLength = record.cubeLength;
    }

    auto abortPageOut = [&](ChunkPageOutRefusalReason reason,
                            const char* message) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = entries_.find(key);
            if (it != entries_.end() &&
                it->second.record.generation == expectedGeneration) {
                Entry& entry = it->second;
                entry.record.residency = ChunkResidencyState::Resident;
                entry.record.pendingDetach = false;
                if (entry.regionRegistered && controller_ != nullptr &&
                    config_.registerRegionsWithMemoryController) {
                    (void)controller_->regionResidency().abortPageOut(
                        regionIdForKey(key));
                }
                refreshRegionLocked(entry);
            }
        }
        refusal(reason, key, outReason, message);
        ChunkLifecycleEvent event;
        event.kind = ChunkLifecycleEvent::Kind::PageOutAborted;
        event.key = key;
        event.generation = expectedGeneration;
        event.message = message != nullptr ? message : "";
        publishEvent(event);
    };

    ChunkExternalConsumerGate* gate = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        gate = gate_;
    }
    if (gate == nullptr) {
        abortPageOut(ChunkPageOutRefusalReason::ExternalConsumerGateMissing,
                     "no external-consumer quiescence gate registered");
        if (outReason != nullptr)
            *outReason = ChunkPageOutRefusalReason::ExternalConsumerGateMissing;
        return ChunkResult::fail(ChunkErrorCode::UnsupportedOperation,
                                 "no external-consumer quiescence gate registered",
                                 key);
    }
    std::string gateReason;
    bool quiescent = false;
    try {
        quiescent = gate->acknowledgeQuiescent(key, expectedGeneration,
                                               &gateReason);
    } catch (...) {
        quiescent = false;
        gateReason = "external-consumer gate threw";
    }
    if (!quiescent) {
        abortPageOut(ChunkPageOutRefusalReason::ExternalConsumerNotQuiescent,
                     gateReason.empty() ? "external consumers not quiescent"
                                        : gateReason.c_str());
        if (outReason != nullptr)
            *outReason = ChunkPageOutRefusalReason::ExternalConsumerNotQuiescent;
        return ChunkResult::fail(
            ChunkErrorCode::InvalidState,
            gateReason.empty() ? "external consumers not quiescent"
                               : gateReason,
            key);
    }

    // Revalidate mutable ledger state after the external gate round-trip.
    {
        bool stillEligible = true;
        ChunkPageOutRefusalReason revalidateReason =
            ChunkPageOutRefusalReason::None;
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = entries_.find(key);
        if (it == entries_.end()) {
            stillEligible = false;
            revalidateReason = ChunkPageOutRefusalReason::NotRegistered;
        } else if (it->second.record.generation != expectedGeneration ||
                   it->second.record.residency !=
                       ChunkResidencyState::Unloading) {
            stillEligible = false;
            revalidateReason = ChunkPageOutRefusalReason::StaleGeneration;
        } else {
            ChunkLedgerState ledger;
            if (pager_ != nullptr &&
                pager_->queryLedger(key, ledger).success) {
                updateLedgerLocked(it->second, ledger);
                if (it->second.record.dirty || ledger.dirty) {
                    stillEligible = false;
                    revalidateReason = ChunkPageOutRefusalReason::Dirty;
                } else if (it->second.record.currentRevision !=
                               it->second.record.persistedRevision ||
                           ledger.currentRevision !=
                               ledger.persistedRevision) {
                    stillEligible = false;
                    revalidateReason =
                        ChunkPageOutRefusalReason::PersistedRevisionMismatch;
                }
            }
            if (it->second.record.pinCount != 0u) {
                stillEligible = false;
                revalidateReason = ChunkPageOutRefusalReason::Pinned;
            } else if (it->second.record.activeUsers != 0u) {
                stillEligible = false;
                revalidateReason = ChunkPageOutRefusalReason::ActiveUsers;
            } else if (it->second.record.readerCount != 0u) {
                stillEligible = false;
                revalidateReason = ChunkPageOutRefusalReason::ReaderGuard;
            }
        }
        if (!stillEligible) {
            // Preserve original generation check when record still exists.
            auto it2 = entries_.find(key);
            if (it2 != entries_.end() &&
                it2->second.record.generation == expectedGeneration &&
                it2->second.record.residency == ChunkResidencyState::Unloading) {
                it2->second.record.residency = ChunkResidencyState::Resident;
                it2->second.record.pendingDetach = false;
                if (it2->second.regionRegistered && controller_ != nullptr &&
                    config_.registerRegionsWithMemoryController) {
                    (void)controller_->regionResidency().abortPageOut(
                        regionIdForKey(key));
                }
                refreshRegionLocked(it2->second);
            }
            refusal(revalidateReason, key, outReason,
                    "chunk eligibility changed before detach");
            return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                     "chunk eligibility changed before detach",
                                     key);
        }
    }

    OctreeMemoryStats beforeStats;
    OctreeMemoryStats afterStats;
    ChunkOctreeAttachment::Measure removed;
    ChunkResult detachResult;
    std::uint64_t detachWaitNs = 0;
    std::uint64_t detachHoldNs = 0;
    ChunkLifecycleEvent event;
    bool finalized = false;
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
            // Finalize state while still holding treeMutex so no apply can
            // interleave between detach and PagedOut publication; lock order
            // treeMutex -> metadata is allowed (metadata never waits tree).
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
            if (it != entries_.end() &&
                it->second.record.generation == expectedGeneration &&
                it->second.record.residency == ChunkResidencyState::Unloading) {
                Entry& entry = it->second;
                finalized = true;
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
                event.kind = ChunkLifecycleEvent::Kind::PageOutCompleted;
                event.key = key;
                event.revision = entry.record.currentRevision;
                event.persistedRevision = entry.record.persistedRevision;
                event.generation = entry.record.generation;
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
        abortPageOut(reason, detachResult.error.message.c_str());
        if (outReason != nullptr) *outReason = reason;
        return detachResult;
    }
    if (!finalized) {
        refusal(ChunkPageOutRefusalReason::StaleGeneration, key, outReason,
                "chunk record changed during detach");
        return ChunkResult::fail(ChunkErrorCode::InvalidState,
                                 "chunk record changed during detach", key);
    }
    if (outReason != nullptr) *outReason = ChunkPageOutRefusalReason::None;
    publishEvent(event);
    return ChunkResult::ok();
}

ChunkResult ChunkResidencyManager::processCompletions(std::size_t maxCount) {
    if (!initialized() || pager_ == nullptr) {
        return ChunkResult::fail(ChunkErrorCode::PagerStopped,
                                 "chunk residency manager is not running");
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
    if (controller_ != nullptr && config_.enablePressurePolicy)
        controller_->updatePressure(false);
    ChunkResult result = processCompletions();
    if (!result.success) return result;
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
            if (pageOut(candidate.key).success) {
                ++pagedOut;
                ++maintenancePageOuts_;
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
