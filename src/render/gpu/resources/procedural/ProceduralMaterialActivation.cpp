#include "src/render/gpu/resources/procedural/ProceduralMaterialActivation.hpp"

#include <algorithm>
#include <limits>

#include "src/core/types/BrushIndex.hpp"
#include "src/geometry/procedural/StadiumMaterialProfiles.hpp"

namespace {

void setError(std::string* error, const std::string& text) {
    if (error) *error = text;
}

} // namespace

ProceduralMaterialActivation::ProceduralMaterialActivation(
    std::uint32_t slotCapacity) {
    configureSlots(slotCapacity);
}

void ProceduralMaterialActivation::configureSlots(
    std::uint32_t slotCapacity) {
    std::lock_guard<std::mutex> lock(mutex_);
    slotCapacity_ = slotCapacity;
    slotBase_.assign(slotCapacity_, -1);
    slotLastUse_.assign(slotCapacity_, 0);
    baseToSlot_.clear();
    nextUse_ = 0;
}

void ProceduralMaterialActivation::clearAll() {
    std::lock_guard<std::mutex> lock(mutex_);
    currentGeneration_ = 0;
    nextUse_ = 0;
    slotCapacity_ = 0;
    slotBase_.clear();
    slotLastUse_.clear();
    baseToSlot_.clear();
    pinnedBases_.clear();
    pendingBrushes_.clear();
}

void ProceduralMaterialActivation::beginGeneration(
    std::uint64_t generation) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (generation == 0 || generation == currentGeneration_) return;
    // Scene replacement releases every pin owned by the previous generation
    // and discards obsolete queued requests.
    pinnedBases_.clear();
    pendingBrushes_.clear();
    currentGeneration_ = generation;
}

void ProceduralMaterialActivation::endGeneration(std::uint64_t generation) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (currentGeneration_ == 0 || generation != currentGeneration_) return;
    pinnedBases_.clear();
    pendingBrushes_.clear();
    currentGeneration_ = 0;
}

std::uint64_t ProceduralMaterialActivation::currentGeneration() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return currentGeneration_;
}

bool ProceduralMaterialActivation::requestBrush(std::uint64_t generation,
                                                int rawBrush) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (generation == 0 || generation != currentGeneration_)
        return false;
    if (!isValidBrush(rawBrush)) return false;
    pendingBrushes_.insert(rawBrush);
    return true;
}

bool ProceduralMaterialActivation::requestCurrentBrush(int rawBrush) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (currentGeneration_ == 0 || !isValidBrush(rawBrush)) return false;
    pendingBrushes_.insert(rawBrush);
    return true;
}

bool ProceduralMaterialActivation::takeRequests(
    std::uint64_t generation, std::vector<int>& out, std::string* error) {
    std::lock_guard<std::mutex> lock(mutex_);
    out.clear();
    if (generation == 0 || generation != currentGeneration_) {
        setError(error, "obsolete procedural material activation generation " +
                            std::to_string(generation));
        return false;
    }
    out.assign(pendingBrushes_.begin(), pendingBrushes_.end());
    pendingBrushes_.clear();
    if (error) error->clear();
    return true;
}

bool ProceduralMaterialActivation::pinBase(std::uint32_t base,
                                           std::uint64_t generation,
                                           std::string* error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (generation == 0 || generation != currentGeneration_) {
        setError(error, "cannot pin procedural base for obsolete generation " +
                            std::to_string(generation));
        return false;
    }
    const auto it = pinnedBases_.find(base);
    if (it != pinnedBases_.end()) {
        if (it->second == generation) {
            if (error) error->clear();
            return true;
        }
        setError(error, "procedural base " + std::to_string(base) +
                            " already pinned by another generation");
        return false;
    }
    if (slotCapacity_ == 0) {
        setError(error, "no procedural cache slots configured");
        return false;
    }
    if (pinnedBases_.size() >= slotCapacity_) {
        setError(error, "procedural cache slot capacity exhausted by pinned "
                        "bases");
        return false;
    }
    pinnedBases_[base] = generation;
    if (error) error->clear();
    return true;
}

bool ProceduralMaterialActivation::isBasePinned(std::uint32_t base) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return pinnedBases_.find(base) != pinnedBases_.end();
}

bool ProceduralMaterialActivation::isBasePinnedBy(
    std::uint32_t base, std::uint64_t generation) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = pinnedBases_.find(base);
    return it != pinnedBases_.end() && it->second == generation;
}

void ProceduralMaterialActivation::unpinGeneration(
    std::uint64_t generation) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = pinnedBases_.begin(); it != pinnedBases_.end();) {
        if (it->second == generation) it = pinnedBases_.erase(it);
        else ++it;
    }
}

std::uint32_t ProceduralMaterialActivation::pinnedBaseCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return static_cast<std::uint32_t>(pinnedBases_.size());
}

std::vector<std::uint32_t>
ProceduralMaterialActivation::pinnedBasesForGeneration(
    std::uint64_t generation) const {
    std::vector<std::uint32_t> out;
    if (generation == 0) return out;
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& [base, owner] : pinnedBases_) {
        if (owner == generation) out.push_back(base);
    }
    std::sort(out.begin(), out.end());
    return out;
}

int ProceduralMaterialActivation::slotForBase(std::uint32_t base) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = baseToSlot_.find(base);
    return it == baseToSlot_.end() ? -1 : it->second;
}

void ProceduralMaterialActivation::touchBase(std::uint32_t base) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = baseToSlot_.find(base);
    if (it == baseToSlot_.end()) return;
    if (it->second >= 0 &&
        static_cast<std::size_t>(it->second) < slotLastUse_.size())
        slotLastUse_[static_cast<std::size_t>(it->second)] = ++nextUse_;
}

int ProceduralMaterialActivation::assignBase(
    std::uint32_t base, std::uint32_t* outEvictedBase) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (outEvictedBase) *outEvictedBase = std::numeric_limits<std::uint32_t>::max();
    if (slotCapacity_ == 0) return -1;
    if (const auto existing = baseToSlot_.find(base);
        existing != baseToSlot_.end()) {
        const int slot = existing->second;
        if (slot >= 0 &&
            static_cast<std::size_t>(slot) < slotLastUse_.size())
            slotLastUse_[static_cast<std::size_t>(slot)] = ++nextUse_;
        return slot;
    }
    int slot = -1;
    for (std::uint32_t i = 0; i < slotCapacity_; ++i) {
        if (slotBase_[i] < 0) {
            slot = static_cast<int>(i);
            break;
        }
    }
    if (slot < 0) {
        std::uint64_t oldest = std::numeric_limits<std::uint64_t>::max();
        for (std::uint32_t i = 0; i < slotCapacity_; ++i) {
            const int oldBase = slotBase_[i];
            if (oldBase < 0) continue;
            if (pinnedBases_.find(static_cast<std::uint32_t>(oldBase)) !=
                pinnedBases_.end()) {
                continue; // active pinned base is never an eviction victim
            }
            // Dedicated Football Stadium material bases are protected from
            // silent LRU eviction: the cache reserve is sized to hold the full
            // active stadium program set, and exceeding it must fail loudly
            // (capacity exhausted) instead of falling back to cache layer 0.
            if (StadiumMaterialProfiles::validMaterialBase(
                    static_cast<std::uint32_t>(oldBase))) {
                continue;
            }
            if (slotLastUse_[i] < oldest) {
                oldest = slotLastUse_[i];
                slot = static_cast<int>(i);
            }
        }
        if (slot < 0) return -1; // every slot is pinned
        const int oldBase = slotBase_[static_cast<std::size_t>(slot)];
        baseToSlot_.erase(static_cast<std::uint32_t>(oldBase));
        if (outEvictedBase)
            *outEvictedBase = static_cast<std::uint32_t>(oldBase);
    }
    baseToSlot_[base] = slot;
    slotBase_[static_cast<std::size_t>(slot)] = static_cast<int>(base);
    slotLastUse_[static_cast<std::size_t>(slot)] = ++nextUse_;
    return slot;
}

std::uint32_t ProceduralMaterialActivation::slotCapacity() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return slotCapacity_;
}
