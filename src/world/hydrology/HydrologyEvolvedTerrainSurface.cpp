#include "src/world/hydrology/HydrologyEvolvedTerrainSurface.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace {
bool finiteFloat(float value) { return std::isfinite(value); }
}

HydrologyEvolvedTerrainSurface::HydrologyEvolvedTerrainSurface(
    std::shared_ptr<const HeightFunction> baseHeightFunction,
    std::shared_ptr<const SignedDistanceFunction> baseDistanceFunction,
    std::shared_ptr<const HydrologyEvolutionField> field,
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
    columnStep_ =
        std::max(1.0f, std::min(requested, field_->cellStepMeters()));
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
    std::vector<float> heights(
        static_cast<std::size_t>(gridWidth) *
            static_cast<std::size_t>(gridHeight),
        min.y);
    for (int row = 0; row < gridHeight; ++row) {
        const float z = min.z + static_cast<float>(row) * columnStep_;
        const std::size_t base =
            static_cast<std::size_t>(row) *
            static_cast<std::size_t>(gridWidth);
        for (int col = 0; col < gridWidth; ++col) {
            const float x = min.x + static_cast<float>(col) * columnStep_;
            heights[base + static_cast<std::size_t>(col)] =
                clampHeight(field_->heightAt(x, z));
        }
    }
    valid_ = grid_.bakeFromHeights(mapBounds_, columnStep_,
                                   std::move(heights));
}

float HydrologyEvolvedTerrainSurface::clampHeight(float height) const {
    if (!finiteFloat(height)) height = 0.0f;
    const glm::vec3 min = mapBounds_.getMin();
    const glm::vec3 max = mapBounds_.getMax();
    const float margin =
        std::min(1.0f, 0.25f * std::max(0.0f, max.y - min.y));
    return std::clamp(height, min.y + margin, max.y - margin);
}

float HydrologyEvolvedTerrainSurface::evaluateHeight(float x, float z) const {
    if (!field_) return 0.0f;
    return clampHeight(field_->heightAt(x, z));
}

float HydrologyEvolvedTerrainSurface::getHeightAt(float x, float z) const {
    if (!valid_) return baseHeight_ ? baseHeight_->getHeightAt(x, z) : 0.0f;
    if (!finiteFloat(x) || !finiteFloat(z)) return 0.0f;
    float height = 0.0f;
    if (grid_.heightAt(x, z, height)) return height;
    return evaluateHeight(x, z);
}

float HydrologyEvolvedTerrainSurface::distance(const glm::vec3& p) const {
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

bool HydrologyEvolvedTerrainSurface::isInfinite() const {
    return baseSdf_ ? baseSdf_->isInfinite() : true;
}

ContainmentType HydrologyEvolvedTerrainSurface::check(
    const BoundingCube& cube) const {
    if (!valid_ && baseSdf_) return baseSdf_->check(cube);
    (void)cube;
    return ContainmentType::Intersects;
}

bool HydrologyEvolvedTerrainSurface::isContained(
    const BoundingCube& cube) const {
    if (!valid_ && baseSdf_) return baseSdf_->isContained(cube);
    (void)cube;
    return false;
}

bool HydrologyEvolvedTerrainSurface::rebuildRegion(float minX, float minZ,
                                                   float maxX, float maxZ) {
    if (!valid_ || !field_ || !finiteFloat(minX) || !finiteFloat(minZ) ||
        !finiteFloat(maxX) || !finiteFloat(maxZ)) {
        return false;
    }
    if (minX > maxX) std::swap(minX, maxX);
    if (minZ > maxZ) std::swap(minZ, maxZ);
    const glm::vec3 min = mapBounds_.getMin();
    const glm::vec3 max = mapBounds_.getMax();
    minX = std::clamp(minX, min.x, max.x);
    maxX = std::clamp(maxX, min.x, max.x);
    minZ = std::clamp(minZ, min.z, max.z);
    maxZ = std::clamp(maxZ, min.z, max.z);
    const int gridWidth = grid_.width();
    const int gridHeight = grid_.height();
    if (gridWidth < 2 || gridHeight < 2) return false;
    const int minCol = std::clamp(
        static_cast<int>(std::floor((minX - min.x) / columnStep_)), 0,
        gridWidth - 1);
    const int maxCol = std::clamp(
        static_cast<int>(std::ceil((maxX - min.x) / columnStep_)), 0,
        gridWidth - 1);
    const int minRow = std::clamp(
        static_cast<int>(std::floor((minZ - min.z) / columnStep_)), 0,
        gridHeight - 1);
    const int maxRow = std::clamp(
        static_cast<int>(std::ceil((maxZ - min.z) / columnStep_)), 0,
        gridHeight - 1);
    std::vector<float> heights = grid_.heights();
    if (heights.size() !=
        static_cast<std::size_t>(gridWidth) *
            static_cast<std::size_t>(gridHeight)) {
        return false;
    }
    for (int row = minRow; row <= maxRow; ++row) {
        const float z = min.z + static_cast<float>(row) * columnStep_;
        const std::size_t base =
            static_cast<std::size_t>(row) *
            static_cast<std::size_t>(gridWidth);
        for (int col = minCol; col <= maxCol; ++col) {
            const float x = min.x + static_cast<float>(col) * columnStep_;
            heights[base + static_cast<std::size_t>(col)] =
                clampHeight(field_->heightAt(x, z));
        }
    }
    return grid_.replaceHeightsInRegion(std::move(heights), minCol, minRow,
                                        maxCol, maxRow);
}

std::size_t HydrologyEvolvedTerrainSurface::memoryBytes() const {
    return sizeof(*this) + grid_.memoryBytes();
}
