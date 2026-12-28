#include "src/world/erosion/ErodedTerrainSurface.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace {
bool finiteFloat(float value) { return std::isfinite(value); }
} // namespace

ErodedTerrainSurface::ErodedTerrainSurface(
    std::shared_ptr<const HeightFunction> baseHeightFunction,
    std::shared_ptr<const SignedDistanceFunction> baseDistanceFunction,
    std::shared_ptr<const ErosionField> field,
    const BoundingBox& mapBounds, float columnStepMeters)
    : baseHeight_(std::move(baseHeightFunction)),
      baseSdf_(std::move(baseDistanceFunction)),
      field_(std::move(field)),
      mapBounds_(mapBounds) {
    if (!baseHeight_ || !baseSdf_ || !field_ || !field_->valid()) return;
    const float requested = finiteFloat(columnStepMeters) &&
                                    columnStepMeters > 0.0f
                                ? columnStepMeters
                                : field_->cellStepMeters();
    columnStep_ = std::max(1.0f, std::min(requested,
                                          field_->cellStepMeters()));
    const glm::vec3 min = mapBounds_.getMin();
    const glm::vec3 max = mapBounds_.getMax();
    const float width = max.x - min.x;
    const float depth = max.z - min.z;
    if (!(width > 0.0f) || !(depth > 0.0f) || !(columnStep_ > 0.0f)) return;
    const int gridWidth =
        static_cast<int>(std::ceil(width / columnStep_)) + 1;
    const int gridHeight =
        static_cast<int>(std::ceil(depth / columnStep_)) + 1;
    if (gridWidth < 2 || gridHeight < 2) return;
    const std::size_t nodeCount =
        static_cast<std::size_t>(gridWidth) *
        static_cast<std::size_t>(gridHeight);
    std::vector<float> heights(nodeCount, min.y);
    const float margin =
        std::min(1.0f, 0.25f * std::max(0.0f, max.y - min.y));
    for (int row = 0; row < gridHeight; ++row) {
        const float z = min.z + static_cast<float>(row) * columnStep_;
        const std::size_t rowBase =
            static_cast<std::size_t>(row) *
            static_cast<std::size_t>(gridWidth);
        for (int col = 0; col < gridWidth; ++col) {
            const float x = min.x + static_cast<float>(col) * columnStep_;
            float height = field_->erodedHeightAt(x, z);
            if (!finiteFloat(height)) {
                height = baseHeight_->getHeightAt(x, z);
            }
            if (!finiteFloat(height)) height = 0.0f;
            heights[rowBase + static_cast<std::size_t>(col)] =
                std::clamp(height, min.y + margin, max.y - margin);
        }
    }
    valid_ = grid_.bakeFromHeights(
        mapBounds_, columnStep_, std::move(heights));
}

float ErodedTerrainSurface::evaluateHeight(float x, float z) const {
    if (!field_) return 0.0f;
    float height = field_->erodedHeightAt(x, z);
    if (!finiteFloat(height)) return 0.0f;
    const glm::vec3 min = mapBounds_.getMin();
    const glm::vec3 max = mapBounds_.getMax();
    const float margin =
        std::min(1.0f, 0.25f * std::max(0.0f, max.y - min.y));
    return std::clamp(height, min.y + margin, max.y - margin);
}

float ErodedTerrainSurface::getHeightAt(float x, float z) const {
    if (!valid_) return baseHeight_ ? baseHeight_->getHeightAt(x, z) : 0.0f;
    if (!finiteFloat(x) || !finiteFloat(z)) return 0.0f;
    float height = 0.0f;
    if (grid_.heightAt(x, z, height)) return height;
    return evaluateHeight(x, z);
}

float ErodedTerrainSurface::distance(const glm::vec3& p) const {
    if (!valid_) return baseSdf_ ? baseSdf_->distance(p) : 0.0f;
    if (grid_.hasSlopeBounds()) {
        float height = 0.0f;
        float slope = 0.0f;
        if (grid_.columnAt(p.x, p.z, height, slope)) {
            const float gap = p.y - height;
            const float scaled =
                std::abs(gap) / std::sqrt(1.0f + slope * slope);
            const float magnitude = std::min(scaled, grid_.probeRadius());
            return gap >= 0.0f ? magnitude : -magnitude;
        }
    }
    const float height = evaluateHeight(p.x, p.z);
    const float slopeBound = grid_.hasSlopeBounds()
        ? grid_.globalMaxSlope() + 1.0f
        : 4.0f;
    const float radius = grid_.hasSlopeBounds()
        ? std::max(grid_.probeRadius(), 4.0f * columnStep_)
        : 4.0f * columnStep_;
    const float gap = p.y - height;
    const float scaled =
        std::abs(gap) / std::sqrt(1.0f + slopeBound * slopeBound);
    const float magnitude = std::min(scaled, radius);
    return gap >= 0.0f ? magnitude : -magnitude;
}

bool ErodedTerrainSurface::isInfinite() const {
    return baseSdf_ ? baseSdf_->isInfinite() : true;
}

ContainmentType ErodedTerrainSurface::check(
    const BoundingCube& cube) const {
    if (!valid_ && baseSdf_) return baseSdf_->check(cube);
    (void)cube;
    return ContainmentType::Intersects;
}

bool ErodedTerrainSurface::isContained(const BoundingCube& cube) const {
    if (!valid_ && baseSdf_) return baseSdf_->isContained(cube);
    (void)cube;
    return false;
}

std::size_t ErodedTerrainSurface::memoryBytes() const {
    return sizeof(*this) + grid_.memoryBytes();
}
