#include "src/core/memory/MemoryRegionResidency.hpp"

#include <algorithm>

void MemoryRegionResidency::registerRegion(const RegionRecord& record,
                                           bool keepRuntime) {
    if (record.id == kMemoryRegionGlobal) return;
    std::lock_guard<std::mutex> lock(mutex_);
    auto [it, inserted] = regions_.try_emplace(record.id, record);
    if (!inserted) {
        const RegionRecord previous = it->second;
        it->second = record;
        if (keepRuntime) {
            it->second.state = previous.state;
            it->second.generation = previous.generation;
            it->second.lastUseTick = previous.lastUseTick;
            it->second.inFlight = previous.inFlight;
            // Protection/runtime counters are never reset by a metadata
            // descriptor update.
            it->second.pinCount = previous.pinCount;
            it->second.activeUsers = previous.activeUsers;
            it->second.pagingOut = previous.pagingOut;
            it->second.pagingIn = previous.pagingIn;
            if (record.bytes == 0 && previous.state == RegionState::Resident)
                it->second.bytes = previous.bytes;
        }
    } else {
        if (it->second.generation == 0)
            it->second.generation = nextGeneration_++;
        if (it->second.lastUseTick == 0) it->second.lastUseTick = tick_;
    }
    if (it->second.authoritative)
        it->second.category = MemoryCategory::AuthoritativeWorld;
}

bool MemoryRegionResidency::eraseRegion(MemoryRegionId id) {
    std::lock_guard<std::mutex> lock(mutex_);
    return regions_.erase(id) != 0;
}

void MemoryRegionResidency::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    regions_.clear();
    tick_ = 0;
    nextGeneration_ = 1;
}

bool MemoryRegionResidency::setState(MemoryRegionId id, RegionState state) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(id);
    if (it == regions_.end()) return false;
    it->second.state = state;
    if (state != RegionState::Resident) {
        // Keep bytes only while in flight; unloaded/evicted regions own none.
        if (state != RegionState::Loading) it->second.bytes = 0;
        it->second.inFlight = false;
    }
    return true;
}

bool MemoryRegionResidency::setInFlight(MemoryRegionId id, bool inFlight) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(id);
    if (it == regions_.end()) return false;
    it->second.inFlight = inFlight;
    return true;
}

bool MemoryRegionResidency::setAuthoritative(MemoryRegionId id,
                                             bool authoritative) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(id);
    if (it == regions_.end()) return false;
    it->second.authoritative = authoritative;
    if (authoritative)
        it->second.category = MemoryCategory::AuthoritativeWorld;
    return true;
}

bool MemoryRegionResidency::setUnsavedChanges(MemoryRegionId id,
                                              bool unsavedChanges) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(id);
    if (it == regions_.end()) return false;
    it->second.unsavedChanges = unsavedChanges;
    return true;
}

bool MemoryRegionResidency::setBytes(MemoryRegionId id,
                                     std::uint64_t bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(id);
    if (it == regions_.end()) return false;
    it->second.bytes = bytes;
    return true;
}

bool MemoryRegionResidency::touch(MemoryRegionId id, float cameraDistance) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(id);
    if (it == regions_.end()) return false;
    it->second.lastUseTick = ++tick_;
    if (cameraDistance >= 0.0f) it->second.cameraDistance = cameraDistance;
    return true;
}

bool MemoryRegionResidency::pin(MemoryRegionId id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(id);
    if (it == regions_.end()) return false;
    ++it->second.pinCount;
    return true;
}

bool MemoryRegionResidency::unpin(MemoryRegionId id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(id);
    if (it == regions_.end() || it->second.pinCount == 0) return false;
    --it->second.pinCount;
    return true;
}

bool MemoryRegionResidency::acquireUser(MemoryRegionId id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(id);
    if (it == regions_.end()) return false;
    ++it->second.activeUsers;
    it->second.lastUseTick = ++tick_;
    return true;
}

bool MemoryRegionResidency::releaseUser(MemoryRegionId id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(id);
    if (it == regions_.end() || it->second.activeUsers == 0) return false;
    --it->second.activeUsers;
    it->second.lastUseTick = ++tick_;
    return true;
}

bool MemoryRegionResidency::recordLoaded(MemoryRegionId id,
                                         std::uint64_t bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(id);
    if (it == regions_.end()) return false;
    it->second.state = RegionState::Resident;
    it->second.bytes = bytes;
    it->second.inFlight = false;
    it->second.lastUseTick = ++tick_;
    if (it->second.generation == 0)
        it->second.generation = nextGeneration_++;
    return true;
}

bool MemoryRegionResidency::beginPageOut(MemoryRegionId id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(id);
    if (it == regions_.end()) return false;
    if (it->second.state != RegionState::Resident ||
        it->second.pagingOut || it->second.pagingIn)
        return false;
    it->second.pagingOut = true;
    it->second.inFlight = true;
    return true;
}

bool MemoryRegionResidency::completePageOut(MemoryRegionId id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(id);
    if (it == regions_.end()) return false;
    if (!it->second.pagingOut) return false;
    it->second.state = RegionState::Evicted;
    it->second.bytes = 0;
    it->second.pagingOut = false;
    it->second.inFlight = false;
    it->second.lastUseTick = ++tick_;
    if (nextGeneration_ <= it->second.generation)
        nextGeneration_ = it->second.generation + 1;
    it->second.generation = nextGeneration_++;
    return true;
}

bool MemoryRegionResidency::abortPageOut(MemoryRegionId id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(id);
    if (it == regions_.end()) return false;
    if (!it->second.pagingOut) return false;
    it->second.pagingOut = false;
    it->second.inFlight = false;
    return true;
}

bool MemoryRegionResidency::beginPageIn(MemoryRegionId id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(id);
    if (it == regions_.end()) return false;
    if (it->second.state == RegionState::Resident ||
        it->second.pagingIn || it->second.pagingOut)
        return false;
    it->second.state = RegionState::Loading;
    it->second.bytes = 0;
    it->second.pagingIn = true;
    it->second.inFlight = true;
    it->second.lastUseTick = ++tick_;
    return true;
}

bool MemoryRegionResidency::completePageIn(MemoryRegionId id,
                                           std::uint64_t bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(id);
    if (it == regions_.end()) return false;
    if (!it->second.pagingIn) return false;
    it->second.state = RegionState::Resident;
    it->second.bytes = bytes;
    it->second.pagingIn = false;
    it->second.inFlight = false;
    it->second.lastUseTick = ++tick_;
    if (nextGeneration_ <= it->second.generation)
        nextGeneration_ = it->second.generation + 1;
    it->second.generation = nextGeneration_++;
    return true;
}

bool MemoryRegionResidency::abortPageIn(MemoryRegionId id, bool failed) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(id);
    if (it == regions_.end()) return false;
    if (!it->second.pagingIn) return false;
    it->second.state = failed ? RegionState::Failed : RegionState::Evicted;
    it->second.bytes = 0;
    it->second.pagingIn = false;
    it->second.inFlight = false;
    if (nextGeneration_ <= it->second.generation)
        nextGeneration_ = it->second.generation + 1;
    it->second.generation = nextGeneration_++;
    return true;
}

bool MemoryRegionResidency::setPersistence(
    MemoryRegionId id, std::uint64_t currentRevision,
    std::uint64_t persistedRevision, bool persisted, bool durableCurrent,
    std::uint64_t fileBytes, std::uint32_t fileCrc32,
    std::uint8_t durability) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(id);
    if (it == regions_.end()) return false;
    it->second.currentRevision = currentRevision;
    it->second.persistedRevision = persistedRevision;
    it->second.persisted = persisted;
    it->second.durableCurrent = durableCurrent;
    it->second.persistedFileBytes = fileBytes;
    it->second.persistedFileCrc32 = fileCrc32;
    it->second.durability = durability;
    return true;
}

bool MemoryRegionResidency::find(MemoryRegionId id,
                                 RegionRecord& out) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = regions_.find(id);
    if (it == regions_.end()) return false;
    out = it->second;
    return true;
}

std::vector<MemoryRegionResidency::RegionRecord>
MemoryRegionResidency::records() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<RegionRecord> out;
    out.reserve(regions_.size());
    for (const auto& [id, record] : regions_) {
        (void)id;
        out.push_back(record);
    }
    return out;
}

std::uint64_t MemoryRegionResidency::totalBytes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::uint64_t total = 0;
    for (const auto& [id, record] : regions_) {
        (void)id;
        total += record.bytes;
    }
    return total;
}

bool MemoryRegionResidency::isEvictable(const RegionRecord& record) {
    if (record.state != RegionState::Resident) return false;
    if (record.category == MemoryCategory::AuthoritativeWorld ||
        record.authoritative) return false;
    if (record.unsavedChanges) return false;
    if (record.pinCount != 0 || record.activeUsers != 0 || record.inFlight)
        return false;
    if (record.bytes == 0) return false;
    return true;
}

std::vector<MemoryRegionResidency::EvictionCandidate>
MemoryRegionResidency::selectEvictionCandidates(std::uint64_t targetBytes,
                                                MemorySubsystem subsystem,
                                                std::size_t maxCount) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<const RegionRecord*> eligible;
    for (const auto& [id, record] : regions_) {
        (void)id;
        if (!isEvictable(record)) continue;
        if (subsystem != MemorySubsystem::Other &&
            record.subsystem != subsystem)
            continue;
        eligible.push_back(&record);
    }
    // Prefer oldest use at greatest distance and lowest priority. Avoid
    // evicting high-regeneration-cost data unless needed as a tie-break.
    std::sort(eligible.begin(), eligible.end(),
              [](const RegionRecord* a, const RegionRecord* b) {
                if (a->priority != b->priority)
                    return a->priority < b->priority;
                if (a->cameraDistance != b->cameraDistance)
                    return a->cameraDistance > b->cameraDistance;
                if (a->lastUseTick != b->lastUseTick)
                    return a->lastUseTick < b->lastUseTick;
                return a->regenerationCost < b->regenerationCost;
              });
    std::vector<EvictionCandidate> out;
    std::uint64_t accumulated = 0;
    for (const RegionRecord* record : eligible) {
        if (out.size() >= maxCount) break;
        if (targetBytes != 0 && !out.empty() && accumulated >= targetBytes)
            break;
        EvictionCandidate candidate;
        candidate.id = record->id;
        candidate.bytes = record->bytes;
        candidate.eligible = true;
        out.push_back(candidate);
        accumulated += record->bytes;
    }
    return out;
}

std::uint64_t MemoryRegionResidency::evictSafe(std::uint64_t targetBytes,
                                               MemorySubsystem subsystem,
                                               std::size_t maxCount,
                                               std::size_t* outCount) {
    std::uint64_t freed = 0;
    std::size_t count = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<RegionRecord*> eligible;
        for (auto& [id, record] : regions_) {
            (void)id;
            if (!isEvictable(record)) continue;
            if (subsystem != MemorySubsystem::Other &&
                record.subsystem != subsystem)
                continue;
            eligible.push_back(&record);
        }
        std::sort(eligible.begin(), eligible.end(),
                  [](const RegionRecord* a, const RegionRecord* b) {
                    if (a->priority != b->priority)
                        return a->priority < b->priority;
                    if (a->cameraDistance != b->cameraDistance)
                        return a->cameraDistance > b->cameraDistance;
                    if (a->lastUseTick != b->lastUseTick)
                        return a->lastUseTick < b->lastUseTick;
                    return a->regenerationCost < b->regenerationCost;
                  });
        for (RegionRecord* record : eligible) {
            if (count >= maxCount) break;
            if (targetBytes != 0 && count > 0 && freed >= targetBytes) break;
            freed += record->bytes;
            record->bytes = 0;
            record->state = RegionState::Evicted;
            record->lastUseTick = ++tick_;
            if (record->generation == 0)
                record->generation = nextGeneration_++;
            ++count;
        }
    }
    if (outCount) *outCount = count;
    return freed;
}
