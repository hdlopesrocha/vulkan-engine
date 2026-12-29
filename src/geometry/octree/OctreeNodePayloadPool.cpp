#include "src/geometry/octree/OctreeNodePayloadPool.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "src/core/memory/MemoryBudgetController.hpp"

namespace {

uint32_t canonicalFloatBits(float value) {
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    if ((bits & 0x7FFFFFFFu) == 0u) return 0u; // +0 / -0 are numerically equal
    if ((bits & 0x7FFFFFFFu) > 0x7F800000u) return 0x7FC00000u; // canonical qNaN
    return bits;
}

void mix(uint64_t& hash, uint32_t value) {
    hash ^= value;
    hash *= 1099511628211ull;
}

uint32_t vec2Bits(const glm::vec2& v, int i) {
    return canonicalFloatBits(i == 0 ? v.x : v.y);
}

uint32_t vec3Bits(const glm::vec3& v, int i) {
    return canonicalFloatBits(i == 0 ? v.x : (i == 1 ? v.y : v.z));
}

} // namespace

OctreeNodePayloadPool::OctreeNodePayloadPool() = default;

OctreeNodePayloadPool::~OctreeNodePayloadPool() {
    for (auto& shard : shards_) {
        if (!shard) continue;
        std::lock_guard<std::mutex> lock(shard->mutex);
        shard->buckets.clear();
    }
    delete fallbackPayload_;
    fallbackPayload_ = nullptr;
}

void OctreeNodePayloadPool::setMemoryAccount(
    MemoryBudgetController* controller, MemoryRegionId region) {
    region_ = region;
    payloadAllocator_.setMemoryAccount(
        controller, MemoryCategory::AuthoritativeWorld,
        MemorySubsystem::SdfPayload, region);
    budgetController_ = controller;
}

uint64_t OctreeNodePayloadPool::hashPayload(const OctreeNodePayload& value) {
    uint64_t hash = 1469598103934665603ull;
    mix(hash, static_cast<uint32_t>(value.brushIndex));
    mix(hash, static_cast<uint32_t>(value.textureType));
    mix(hash, vec2Bits(value.data, 0));
    mix(hash, vec2Bits(value.data, 1));
    for (int i = 0; i < 3; ++i) mix(hash, vec3Bits(value.hsv, i));
    for (int i = 0; i < 8; ++i) mix(hash, canonicalFloatBits(value.sdf[i]));
    return hash;
}

bool OctreeNodePayloadPool::payloadEqual(const OctreeNodePayload& a,
                                         const OctreeNodePayload& b) {
    if (a.brushIndex != b.brushIndex || a.textureType != b.textureType) return false;
    if (canonicalFloatBits(a.data.x) != canonicalFloatBits(b.data.x) ||
        canonicalFloatBits(a.data.y) != canonicalFloatBits(b.data.y)) return false;
    if (canonicalFloatBits(a.hsv.x) != canonicalFloatBits(b.hsv.x) ||
        canonicalFloatBits(a.hsv.y) != canonicalFloatBits(b.hsv.y) ||
        canonicalFloatBits(a.hsv.z) != canonicalFloatBits(b.hsv.z)) return false;
    for (int i = 0; i < 8; ++i)
        if (canonicalFloatBits(a.sdf[i]) != canonicalFloatBits(b.sdf[i]))
            return false;
    return true;
}

const OctreeNodePayload* OctreeNodePayloadPool::intern(
    const OctreeNodePayload& value) {
    const uint64_t hash = hashPayload(value);
    const size_t index = shardFor(hash);
    if (!shards_[index]) {
        std::lock_guard<std::mutex> lock(statsMutex_);
        if (!shards_[index]) shards_[index] = std::make_unique<Shard>();
    }
    Shard& shard = *shards_[index];
    std::lock_guard<std::mutex> lock(shard.mutex);
    auto& bucket = shard.buckets[hash];
    for (OctreeNodePayload* existing : bucket) {
        if (payloadEqual(*existing, value)) {
            existing->references.fetch_add(1, std::memory_order_relaxed);
            std::lock_guard<std::mutex> statsLock(statsMutex_);
            ++internCalls_;
            ++reusableHits_;
            ++liveReferences_;
            return existing;
        }
    }
    OctreeNodePayload* entry = payloadAllocator_.allocate();
    if (!entry) {
        // Budget denied a new slab: keep the caller alive with a shared
        // immutable default payload instead of corrupting ownership. The
        // caller (OctreeNode::assignPayload) preserves its existing payload
        // when possible; this fallback is only for a freshly initialized node.
        std::lock_guard<std::mutex> statsLock(statsMutex_);
        if (!fallbackPayload_) {
            fallbackPayload_ = new OctreeNodePayload();
            for (int i = 0; i < 8; ++i)
                fallbackPayload_->sdf[i] = INFINITY;
            fallbackPayload_->brushIndex = -1;
        }
        ++internCalls_;
        return fallbackPayload_;
    }
    // Placement-new the copy into the slab slot (Allocator hands raw memory).
    entry = new (entry) OctreeNodePayload(value);
    entry->references.store(1u, std::memory_order_relaxed);
    bucket.push_back(entry);
    {
        std::lock_guard<std::mutex> statsLock(statsMutex_);
        ++internCalls_;
        ++uniquePayloads_;
        ++liveReferences_;
    }
    return entry;
}

void OctreeNodePayloadPool::retain(const OctreeNodePayload* payload) {
    if (!payload || payload == fallbackPayload_) return;
    payload->references.fetch_add(1u, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(statsMutex_);
    ++liveReferences_;
}

void OctreeNodePayloadPool::release(const OctreeNodePayload* payload) {
    if (!payload || payload == fallbackPayload_) return;
    const uint64_t hash = hashPayload(*payload);
    Shard& shard = *shards_[shardFor(hash)];
    bool deleted = false;
    {
        std::lock_guard<std::mutex> lock(shard.mutex);
        const uint32_t before =
            payload->references.fetch_sub(1u, std::memory_order_acq_rel);
        if (before <= 1u) {
            auto it = shard.buckets.find(hash);
            if (it != shard.buckets.end()) {
                auto& bucket = it->second;
                bucket.erase(std::remove(bucket.begin(), bucket.end(), payload),
                             bucket.end());
                if (bucket.empty()) shard.buckets.erase(it);
            }
            payloadAllocator_.deallocate(const_cast<OctreeNodePayload*>(payload));
            deleted = true;
        }
    }
    std::lock_guard<std::mutex> lock(statsMutex_);
    if (deleted && uniquePayloads_ > 0u) --uniquePayloads_;
    if (liveReferences_ > 0u) --liveReferences_;
}

void OctreeNodePayloadPool::reset() {
    for (auto& shardPtr : shards_) {
        if (!shardPtr) continue;
        std::lock_guard<std::mutex> lock(shardPtr->mutex);
        shardPtr->buckets.clear();
    }
    payloadAllocator_.reset();
    std::lock_guard<std::mutex> lock(statsMutex_);
    uniquePayloads_ = 0;
    liveReferences_ = 0;
}

OctreeNodePayloadPoolStats OctreeNodePayloadPool::stats() const {
    OctreeNodePayloadPoolStats result;
    const uint64_t unique = [&]() {
        std::lock_guard<std::mutex> lock(statsMutex_);
        result.internCalls = internCalls_;
        result.reusableHits = reusableHits_;
        result.uniquePayloads = uniquePayloads_;
        result.liveReferences = liveReferences_;
        return uniquePayloads_;
    }();
    result.payloadEntryBytes = sizeof(OctreeNodePayload);
    result.sharedBytesSaved = result.reusableHits * sizeof(OctreeNodePayload);
    result.reservedBytes =
        static_cast<uint64_t>(payloadAllocator_.capacitySlots()) *
        sizeof(OctreeNodePayload);
    result.usedBytes = static_cast<uint64_t>(unique) * sizeof(OctreeNodePayload);
    result.capacitySlots = payloadAllocator_.capacitySlots();
    result.liveSlots = payloadAllocator_.liveSlots();
    result.budgetDeniedCount = payloadAllocator_.budgetDeniedCount();
    return result;
}
