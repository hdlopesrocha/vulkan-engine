#include "src/geometry/physics/SdfBroadPhase.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

SdfBroadPhase::SdfBroadPhase() = default;

void SdfBroadPhase::configure(float cellSize) {
    const float c = std::clamp(cellSize, 0.05f, 10.0f);
    if (c == cellSize_) return;
    cellSize_ = c;
    invCellSize_ = 1.0f / c;
    // Rebuild the cell map for existing bounds.
    cells_.clear();
    for (auto& [id, b] : bounds_) {
        b.cells = cellsFor(b.min, b.max);
        for (const CellKey& key : b.cells) cells_[key].push_back(id);
    }
}

void SdfBroadPhase::clear() {
    bounds_.clear();
    cells_.clear();
    candidatePairs_ = 0;
    cellTests_ = 0;
}

std::vector<SdfBroadPhase::CellKey> SdfBroadPhase::cellsFor(
        const glm::vec3& mn, const glm::vec3& mx) const {
    std::vector<CellKey> out;
    const glm::vec3 pad(1e-4f);
    const glm::vec3 a = (mn - pad) * invCellSize_;
    const glm::vec3 b = (mx + pad) * invCellSize_;
    const int x0 = static_cast<int>(std::floor(a.x));
    const int y0 = static_cast<int>(std::floor(a.y));
    const int z0 = static_cast<int>(std::floor(a.z));
    const int x1 = static_cast<int>(std::floor(b.x));
    const int y1 = static_cast<int>(std::floor(b.y));
    const int z1 = static_cast<int>(std::floor(b.z));
    // Defensive cap for malformed enormous bounds (static ground etc.).
    const int nx = std::min(x1 - x0 + 1, 128);
    const int ny = std::min(y1 - y0 + 1, 128);
    const int nz = std::min(z1 - z0 + 1, 128);
    out.reserve(static_cast<size_t>(std::max(1, nx) * std::max(1, ny) * std::max(1, nz)));
    for (int z = 0; z < nz; ++z)
        for (int y = 0; y < ny; ++y)
            for (int x = 0; x < nx; ++x)
                out.push_back({x0 + x, y0 + y, z0 + z});
    return out;
}

void SdfBroadPhase::unlinkCells(uint32_t bodyId) {
    auto it = bounds_.find(bodyId);
    if (it == bounds_.end()) return;
    for (const CellKey& key : it->second.cells) {
        auto cit = cells_.find(key);
        if (cit == cells_.end()) continue;
        auto& list = cit->second;
        list.erase(std::remove(list.begin(), list.end(), bodyId), list.end());
        if (list.empty()) cells_.erase(cit);
    }
    it->second.cells.clear();
}

void SdfBroadPhase::insert(uint32_t bodyId, const glm::vec3& worldMin,
                           const glm::vec3& worldMax, bool isStatic) {
    unlinkCells(bodyId);
    Bounds b;
    b.min = glm::min(worldMin, worldMax);
    b.max = glm::max(worldMin, worldMax);
    b.isStatic = isStatic;
    b.cells = cellsFor(b.min, b.max);
    for (const CellKey& key : b.cells) cells_[key].push_back(bodyId);
    bounds_[bodyId] = std::move(b);
}

void SdfBroadPhase::remove(uint32_t bodyId) {
    auto it = bounds_.find(bodyId);
    if (it == bounds_.end()) return;
    unlinkCells(bodyId);
    bounds_.erase(it);
}

void SdfBroadPhase::update(uint32_t bodyId, const glm::vec3& worldMin,
                           const glm::vec3& worldMax, bool isStatic) {
    insert(bodyId, worldMin, worldMax, isStatic);
}

void SdfBroadPhase::query(const glm::vec3& worldMin, const glm::vec3& worldMax,
                          std::vector<uint32_t>& outIds) const {
    outIds.clear();
    const std::vector<CellKey> keys = cellsFor(worldMin, worldMax);
    const glm::vec3 qmin = glm::min(worldMin, worldMax);
    const glm::vec3 qmax = glm::max(worldMin, worldMax);
    for (const CellKey& key : keys) {
        auto it = cells_.find(key);
        if (it == cells_.end()) continue;
        for (uint32_t id : it->second) {
            auto bit = bounds_.find(id);
            if (bit == bounds_.end()) continue;
            const Bounds& b = bit->second;
            if (b.max.x < qmin.x || b.min.x > qmax.x ||
                b.max.y < qmin.y || b.min.y > qmax.y ||
                b.max.z < qmin.z || b.min.z > qmax.z)
                continue;
            outIds.push_back(id);
        }
    }
    std::sort(outIds.begin(), outIds.end());
    outIds.erase(std::unique(outIds.begin(), outIds.end()), outIds.end());
}

void SdfBroadPhase::computePairs(std::vector<std::pair<uint32_t, uint32_t>>& outPairs) const {
    outPairs.clear();
    candidatePairs_ = 0;
    cellTests_ = 0;
    for (const auto& [key, ids] : cells_) {
        (void)key;
        if (ids.size() < 2) continue;
        for (size_t i = 0; i < ids.size(); ++i) {
            const uint32_t a = ids[i];
            const auto ita = bounds_.find(a);
            if (ita == bounds_.end()) continue;
            for (size_t j = i + 1; j < ids.size(); ++j) {
                const uint32_t b = ids[j];
                if (a == b) continue;
                const auto itb = bounds_.find(b);
                if (itb == bounds_.end()) continue;
                ++cellTests_;
                if (ita->second.isStatic && itb->second.isStatic) continue;
                const glm::vec3& amn = ita->second.min;
                const glm::vec3& amx = ita->second.max;
                const glm::vec3& bmn = itb->second.min;
                const glm::vec3& bmx = itb->second.max;
                if (amx.x < bmn.x || bmx.x < amn.x ||
                    amx.y < bmn.y || bmx.y < amn.y ||
                    amx.z < bmn.z || bmx.z < amn.z)
                    continue;
                outPairs.emplace_back(std::min(a, b), std::max(a, b));
            }
        }
    }
    std::sort(outPairs.begin(), outPairs.end());
    outPairs.erase(std::unique(outPairs.begin(), outPairs.end()), outPairs.end());
    candidatePairs_ = static_cast<uint64_t>(outPairs.size());
}
