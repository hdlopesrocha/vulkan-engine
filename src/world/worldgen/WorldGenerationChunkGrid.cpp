#include "src/world/worldgen/WorldGenerationChunkGrid.hpp"

#include <algorithm>
#include <cmath>

WorldGenerationChunkGrid::WorldGenerationChunkGrid() = default;

WorldGenerationChunkGrid::WorldGenerationChunkGrid(const BoundingBox& bounds,
                                                   float chunkSizeMeters)
    : bounds_(bounds), chunkSize_(chunkSizeMeters) {
    const glm::vec3 mn = bounds.getMin();
    const glm::vec3 mx = bounds.getMax();
    const float width = mx.x - mn.x;
    const float depth = mx.z - mn.z;
    if (std::isfinite(mn.x) && std::isfinite(mn.z) &&
        std::isfinite(mx.x) && std::isfinite(mx.z) && width > 0.0f &&
        depth > 0.0f && std::isfinite(chunkSizeMeters) &&
        chunkSizeMeters > 0.0f) {
        countX_ = std::max(
            1, static_cast<int>(std::ceil(width / chunkSizeMeters)));
        countZ_ = std::max(
            1, static_cast<int>(std::ceil(depth / chunkSizeMeters)));
        valid_ = true;
    }
}

bool WorldGenerationChunkGrid::chunkCoordAt(float x, float z, int& chunkX,
                                            int& chunkZ) const {
    if (!valid_ || !std::isfinite(x) || !std::isfinite(z)) return false;
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    if (x < mn.x || x > mx.x || z < mn.z || z > mx.z) return false;
    chunkX = std::clamp(
        static_cast<int>(std::floor((x - mn.x) / chunkSize_)), 0, countX_ - 1);
    chunkZ = std::clamp(
        static_cast<int>(std::floor((z - mn.z) / chunkSize_)), 0, countZ_ - 1);
    return true;
}

bool WorldGenerationChunkGrid::chunkIndexAt(float x, float z,
                                            std::size_t& index) const {
    int cx = 0, cz = 0;
    if (!chunkCoordAt(x, z, cx, cz)) return false;
    index = static_cast<std::size_t>(cz) *
                static_cast<std::size_t>(countX_) +
            static_cast<std::size_t>(cx);
    return true;
}

bool WorldGenerationChunkGrid::chunkBounds(int chunkX, int chunkZ,
                                           WorldGenerationRegion& out) const {
    if (!valid_ || chunkX < 0 || chunkX >= countX_ || chunkZ < 0 ||
        chunkZ >= countZ_) {
        return false;
    }
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    out.minX = mn.x + static_cast<float>(chunkX) * chunkSize_;
    out.minZ = mn.z + static_cast<float>(chunkZ) * chunkSize_;
    out.maxX = std::min(mx.x, out.minX + chunkSize_);
    out.maxZ = std::min(mx.z, out.minZ + chunkSize_);
    return out.valid();
}

bool WorldGenerationChunkGrid::chunkBoundsByIndex(
    std::size_t index, WorldGenerationRegion& out) const {
    if (!valid_ || index >= chunkCount()) return false;
    const int cx = static_cast<int>(
        index % static_cast<std::size_t>(countX_));
    const int cz = static_cast<int>(
        index / static_cast<std::size_t>(countX_));
    return chunkBounds(cx, cz, out);
}
