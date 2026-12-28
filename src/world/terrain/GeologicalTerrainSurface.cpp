#include "src/world/terrain/GeologicalTerrainSurface.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>
#include <utility>
#include <vector>

namespace {

bool finiteFloat(float value) {
    return std::isfinite(value);
}

} // namespace

GeologicalTerrainSurface::GeologicalTerrainSurface(
    std::shared_ptr<const HeightFunction> baseHeightFunction,
    std::shared_ptr<const SignedDistanceFunction> baseDistanceFunction,
    const BoundingBox& mapBounds,
    float columnStepMeters,
    const EnvironmentFieldConfig& environmentConfig)
    : baseHeight_(std::move(baseHeightFunction)),
      baseSdf_(std::move(baseDistanceFunction)),
      mapBounds_(mapBounds) {
    EnvironmentFieldConfig config = environmentConfig;
    config.sanitize();
    const float requestedStep = finiteFloat(columnStepMeters) &&
                                        columnStepMeters > 0.0f
                                    ? columnStepMeters
                                    : config.sampleStepMeters;
    columnStep_ = std::max(requestedStep, 1.0f);
    if (!baseHeight_ || !baseSdf_) return;
    if (!config.formation.enabled) {
        valid_ = true;
        return;
    }
    formation_ = std::make_shared<GeologicalFormation>(
        config, mapBounds_, columnStep_);
    if (!formation_->valid()) return;
    valid_ = bakeFinalGrid();
}

bool GeologicalTerrainSurface::bakeFinalGrid() {
    if (!formation_ || !baseHeight_) return false;
    const glm::vec3 min = mapBounds_.getMin();
    const glm::vec3 max = mapBounds_.getMax();
    const float width = max.x - min.x;
    const float depth = max.z - min.z;
    if (!(width > 0.0f) || !(depth > 0.0f) ||
        !(columnStep_ > 0.0f)) {
        return false;
    }
    const int gridWidth =
        static_cast<int>(std::ceil(width / columnStep_)) + 1;
    const int gridHeight =
        static_cast<int>(std::ceil(depth / columnStep_)) + 1;
    if (gridWidth < 2 || gridHeight < 2) return false;

    const std::size_t nodeCount =
        static_cast<std::size_t>(gridWidth) *
        static_cast<std::size_t>(gridHeight);
    std::vector<float> heights(nodeCount, min.y);
    const int rows = gridHeight;
    std::atomic<int> nextRow{0};
    const unsigned hardware = std::thread::hardware_concurrency();
    const unsigned workerCount = std::clamp(
        hardware == 0 ? 1u : hardware, 1u,
        static_cast<unsigned>(rows));
    auto evaluateNode = [&](float x, float z) {
        glm::vec2 warp = formation_->horizontalWarpAt(x, z);
        const float sx = std::clamp(x + warp.x, min.x, max.x);
        const float sz = std::clamp(z + warp.y, min.z, max.z);
        float baseHeight = baseHeight_->getHeightAt(sx, sz);
        if (!finiteFloat(baseHeight))
            baseHeight = baseHeight_->getHeightAt(x, z);
        if (!finiteFloat(baseHeight)) baseHeight = 0.0f;
        float offset = formation_->heightOffsetAt(x, z, baseHeight);
        if (!finiteFloat(offset)) offset = 0.0f;
        float height = baseHeight + offset;
        if (!finiteFloat(height)) height = baseHeight;
        const float margin =
            std::min(1.0f, 0.25f * std::max(0.0f, max.y - min.y));
        return std::clamp(height, min.y + margin, max.y - margin);
    };
    auto work = [&]() {
        for (;;) {
            const int row = nextRow.fetch_add(1, std::memory_order_relaxed);
            if (row >= rows) break;
            const float z = min.z + static_cast<float>(row) * columnStep_;
            const std::size_t base =
                static_cast<std::size_t>(row) *
                static_cast<std::size_t>(gridWidth);
            for (int col = 0; col < gridWidth; ++col) {
                const float x =
                    min.x + static_cast<float>(col) * columnStep_;
                heights[base + static_cast<std::size_t>(col)] =
                    evaluateNode(x, z);
            }
        }
    };
    if (workerCount <= 1) {
        work();
    } else {
        std::vector<std::thread> workers;
        workers.reserve(workerCount);
        for (unsigned i = 0; i < workerCount; ++i)
            workers.emplace_back(work);
        for (std::thread& worker : workers) worker.join();
    }
    return grid_.bakeFromHeights(
        mapBounds_, columnStep_, std::move(heights));
}

float GeologicalTerrainSurface::evaluateUnbakedHeight(float x,
                                                        float z) const {
    if (!baseHeight_) return 0.0f;
    float baseHeight = baseHeight_->getHeightAt(x, z);
    if (!finiteFloat(baseHeight)) return 0.0f;
    if (!formation_ || !formation_->config().enabled)
        return baseHeight;
    const float offset = formation_->heightOffsetAt(x, z, baseHeight);
    if (!finiteFloat(offset)) return baseHeight;
    float height = baseHeight + offset;
    if (!finiteFloat(height)) return baseHeight;
    const glm::vec3 min = mapBounds_.getMin();
    const glm::vec3 max = mapBounds_.getMax();
    const float margin =
        std::min(1.0f, 0.25f * std::max(0.0f, max.y - min.y));
    return std::clamp(height, min.y + margin, max.y - margin);
}

float GeologicalTerrainSurface::getHeightAt(float x, float z) const {
    if (!valid_) return 0.0f;
    if (!formation_ || !formation_->config().enabled) {
        return baseHeight_->getHeightAt(x, z);
    }
    if (!finiteFloat(x) || !finiteFloat(z)) return 0.0f;
    float height = 0.0f;
    if (grid_.heightAt(x, z, height)) return height;
    return evaluateUnbakedHeight(x, z);
}

float GeologicalTerrainSurface::distance(const glm::vec3& p) const {
    if (!valid_) return 0.0f;
    if (!formation_ || !formation_->config().enabled) {
        return baseSdf_->distance(p);
    }
    if (grid_.hasSlopeBounds()) {
        float height = 0.0f;
        float slope = 0.0f;
        if (grid_.columnAt(p.x, p.z, height, slope)) {
            const float gap = p.y - height;
            const float scaled =
                std::abs(gap) / std::sqrt(1.0f + slope * slope);
            const float magnitude =
                std::min(scaled, grid_.probeRadius());
            return gap >= 0.0f ? magnitude : -magnitude;
        }
    }
    const float height = evaluateUnbakedHeight(p.x, p.z);
    const float slopeBound = grid_.hasSlopeBounds()
        ? grid_.globalMaxSlope() + 1.0f
        : 4.0f;
    const float radius = grid_.hasSlopeBounds()
        ? std::max(grid_.probeRadius(), 4.0f * columnStep_)
        : 4.0f * columnStep_;
    const float gap = p.y - height;
    const float scaled = std::abs(gap) / std::sqrt(1.0f + slopeBound * slopeBound);
    const float magnitude = std::min(scaled, radius);
    return gap >= 0.0f ? magnitude : -magnitude;
}

bool GeologicalTerrainSurface::isInfinite() const {
    return baseSdf_ ? baseSdf_->isInfinite() : true;
}

ContainmentType GeologicalTerrainSurface::check(
    const BoundingCube& cube) const {
    if (!formation_ && baseSdf_) return baseSdf_->check(cube);
    (void)cube;
    return ContainmentType::Intersects;
}

bool GeologicalTerrainSurface::isContained(const BoundingCube& cube) const {
    if (!formation_ && baseSdf_) return baseSdf_->isContained(cube);
    (void)cube;
    return false;
}

std::size_t GeologicalTerrainSurface::memoryBytes() const {
    return sizeof(*this) + grid_.memoryBytes() +
           (formation_ ? formation_->memoryBytes() : 0u);
}
