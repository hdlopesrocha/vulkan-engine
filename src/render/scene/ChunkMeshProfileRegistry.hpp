#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

#include "src/render/scene/ChunkMeshProfileSnapshot.hpp"

class ChunkMeshProfileRegistry {
public:
    // Project convention for pool-utilization warnings (see
    // IndirectRenderer::logUtilization).
    static constexpr double kLowUtilizationRatio = 0.25;

    void record(const ChunkMeshProfile& profile) {
        std::lock_guard<std::mutex> lock(mutex_);
        chunks_[key(profile.layer, profile.chunkId)] = profile;
        ++generation_;
    }

    void erase(int32_t layer, uint32_t chunkId) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (chunks_.erase(key(layer, chunkId)) != 0) ++generation_;
    }

    void clearLayer(int32_t layer) {
        std::lock_guard<std::mutex> lock(mutex_);
        const uint64_t prefix = uint64_t(static_cast<uint32_t>(layer)) << 32;
        bool removed = false;
        for (auto it = chunks_.begin(); it != chunks_.end();) {
            if ((it->first & 0xFFFFFFFF00000000ull) == prefix) {
                it = chunks_.erase(it);
                removed = true;
            } else {
                ++it;
            }
        }
        if (removed) ++generation_;
    }

    void clear() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (chunks_.empty()) return;
        chunks_.clear();
        ++generation_;
    }

    std::shared_ptr<const ChunkMeshProfileSnapshot> snapshot() const {
        std::lock_guard<std::mutex> lock(mutex_);
        if (cache_ && cachedGeneration_ == generation_) return cache_;
        auto snap = std::make_shared<ChunkMeshProfileSnapshot>();
        snap->chunks.reserve(chunks_.size());
        for (const auto& kv : chunks_) snap->chunks.push_back(kv.second);
        std::sort(snap->chunks.begin(), snap->chunks.end(),
                  [](const ChunkMeshProfile& a, const ChunkMeshProfile& b) {
                      if (a.layer != b.layer) return a.layer < b.layer;
                      return a.chunkId < b.chunkId;
                  });
        snap->aggregate = aggregate(snap->chunks);
        cache_ = snap;
        cachedGeneration_ = generation_;
        return cache_;
    }

private:
    static uint64_t key(int32_t layer, uint32_t chunkId) {
        return (uint64_t(static_cast<uint32_t>(layer)) << 32) | chunkId;
    }

    static ChunkMeshUtilizationStats stats(std::vector<double> values) {
        ChunkMeshUtilizationStats out;
        if (values.empty()) return out;
        std::sort(values.begin(), values.end());
        out.min = values.front();
        out.max = values.back();
        double sum = 0.0;
        for (double v : values) sum += v;
        out.mean = sum / static_cast<double>(values.size());
        const size_t n = values.size();
        out.median = (n & 1u) ? values[n / 2]
                              : 0.5 * (values[n / 2 - 1] + values[n / 2]);
        return out;
    }

    static ChunkMeshProfileAggregate aggregate(const std::vector<ChunkMeshProfile>& chunks) {
        ChunkMeshProfileAggregate a;
        std::vector<double> vertexUtils, indexUtils, combinedUtils;
        vertexUtils.reserve(chunks.size());
        indexUtils.reserve(chunks.size());
        combinedUtils.reserve(chunks.size());

        for (const ChunkMeshProfile& p : chunks) {
            ++a.chunks;
            switch (p.status) {
                case ChunkMeshProfileStatus::Built: ++a.built; break;
                case ChunkMeshProfileStatus::Empty: ++a.empty; break;
                case ChunkMeshProfileStatus::Failed: ++a.failed; break;
            }
            if (p.overflowed()) ++a.overflowChunks;
            if (!p.hasGeometry()) continue;

            a.crossEdges += p.crossEdgeCount;
            a.vertexCapacity += p.vertexCapacity;
            a.indexCapacity += p.indexCapacity;
            a.vertexCount += p.vertexCount;
            a.indexCount += p.indexCount;

            const double vu = p.vertexUtilization();
            const double iu = p.indexUtilization();
            const double cu = p.combinedUtilization();
            vertexUtils.push_back(vu);
            indexUtils.push_back(iu);
            combinedUtils.push_back(cu);
            if (cu < kLowUtilizationRatio * 100.0) ++a.lowUtilizationChunks;
        }

        a.vertexUtilization = ChunkMeshProfile::percent(a.vertexCount, a.vertexCapacity);
        a.indexUtilization = ChunkMeshProfile::percent(a.indexCount, a.indexCapacity);
        a.combinedUtilization = ChunkMeshProfile::combinedUtilization(
            a.vertexCount, a.indexCount, a.vertexCapacity, a.indexCapacity);

        a.vertexStats = stats(std::move(vertexUtils));
        a.indexStats = stats(std::move(indexUtils));
        a.combinedStats = stats(std::move(combinedUtils));
        return a;
    }

    mutable std::mutex mutex_;
    std::unordered_map<uint64_t, ChunkMeshProfile> chunks_;
    uint64_t generation_ = 1;
    mutable uint64_t cachedGeneration_ = 0;
    mutable std::shared_ptr<const ChunkMeshProfileSnapshot> cache_;
};
