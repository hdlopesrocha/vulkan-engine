#include "src/world/linear/RoadModifiedTerrainSurface.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

namespace {

bool finiteFloat(float value) { return std::isfinite(value); }

} // namespace

RoadModifiedTerrainSurface::RoadModifiedTerrainSurface(
    std::shared_ptr<const HeightFunction> baseHeightFunction,
    std::shared_ptr<const SignedDistanceFunction> baseDistanceFunction,
    std::shared_ptr<const LinearFeatureNetwork> network,
    const BoundingBox& mapBounds, float columnStepMeters)
    : baseHeight_(std::move(baseHeightFunction)),
      baseSdf_(std::move(baseDistanceFunction)),
      network_(std::move(network)),
      mapBounds_(mapBounds) {
    if (!baseHeight_ || !baseSdf_ || !network_ || !network_->valid()) return;
    const float requested = finiteFloat(columnStepMeters) &&
                                    columnStepMeters > 0.0f
                                ? columnStepMeters
                                : network_->config().terrainGridStepMeters;
    columnStep_ = std::max(
        1.0f, std::min(requested,
                       network_->config().terrainGridStepMeters));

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
    baseHeights_.resize(nodeCount);
    std::vector<float> modified(nodeCount);
    for (int row = 0; row < gridHeight; ++row) {
        const float z = min.z + static_cast<float>(row) * columnStep_;
        const std::size_t rowBase =
            static_cast<std::size_t>(row) *
            static_cast<std::size_t>(gridWidth);
        for (int col = 0; col < gridWidth; ++col) {
            const float x = min.x + static_cast<float>(col) * columnStep_;
            const float base = evaluateBaseHeight(x, z);
            baseHeights_[rowBase + static_cast<std::size_t>(col)] = base;
            modified[rowBase + static_cast<std::size_t>(col)] =
                evaluateSurfaceHeight(x, z, base);
        }
    }
    lastUpdatedNodes_ = nodeCount;
    valid_ = grid_.bakeFromHeights(
        mapBounds_, columnStep_, std::move(modified));
}

float RoadModifiedTerrainSurface::evaluateBaseHeight(float x, float z) const {
    if (!baseHeight_ || !finiteFloat(x) || !finiteFloat(z)) return 0.0f;
    const float value = baseHeight_->getHeightAt(x, z);
    return finiteFloat(value) ? value : 0.0f;
}

float RoadModifiedTerrainSurface::evaluateSurfaceHeight(float x, float z,
                                                        float baseHeight) const {
    if (!finiteFloat(baseHeight)) baseHeight = 0.0f;
    float delta = 0.0f;
    if (network_ && network_->valid()) {
        delta = network_->heightDeltaAt(x, z, baseHeight);
        if (!finiteFloat(delta)) delta = 0.0f;
    }
    const float height = baseHeight + delta;
    if (!finiteFloat(height)) return baseHeight;
    const glm::vec3 min = mapBounds_.getMin();
    const glm::vec3 max = mapBounds_.getMax();
    const float margin =
        std::min(1.0f, 0.25f * std::max(0.0f, max.y - min.y));
    return std::clamp(height, min.y + margin, max.y - margin);
}

float RoadModifiedTerrainSurface::getHeightAt(float x, float z) const {
    if (!valid_) return 0.0f;
    if (!finiteFloat(x) || !finiteFloat(z)) return 0.0f;
    float height = 0.0f;
    if (grid_.heightAt(x, z, height)) return height;
    return evaluateSurfaceHeight(x, z, evaluateBaseHeight(x, z));
}

float RoadModifiedTerrainSurface::distance(const glm::vec3& p) const {
    if (!valid_) return 0.0f;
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
    const float height = evaluateSurfaceHeight(
        p.x, p.z, evaluateBaseHeight(p.x, p.z));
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

bool RoadModifiedTerrainSurface::isInfinite() const {
    return baseSdf_ ? baseSdf_->isInfinite() : true;
}

ContainmentType RoadModifiedTerrainSurface::check(
    const BoundingCube& cube) const {
    if (!valid_ && baseSdf_) return baseSdf_->check(cube);
    (void)cube;
    return ContainmentType::Intersects;
}

bool RoadModifiedTerrainSurface::isContained(const BoundingCube& cube) const {
    if (!valid_ && baseSdf_) return baseSdf_->isContained(cube);
    (void)cube;
    return false;
}

std::size_t RoadModifiedTerrainSurface::memoryBytes() const {
    return sizeof(*this) + baseHeights_.capacity() * sizeof(float) +
           grid_.memoryBytes();
}

bool RoadModifiedTerrainSurface::updateNetwork(
    std::shared_ptr<const LinearFeatureNetwork> network,
    double* outUpdateMs) {
    if (outUpdateMs) *outUpdateMs = 0.0;
    if (!valid_ || !network || !network->valid() || grid_.empty())
        return false;
    const auto start = std::chrono::steady_clock::now();
    std::vector<float> heights = grid_.heights();
    const int gridWidth = grid_.width();
    const int gridHeight = grid_.height();
    const glm::vec3 min = mapBounds_.getMin();

    // Dirty grid rectangle: old/new bounds of features whose curve changed.
    // LinearFeatureNetwork::withUpdatedFeature() reuses unchanged shared curve
    // pointers, so an edit only dirties that feature's old and new influence
    // rectangles. A fresh/different network (all pointers differ) conservatively
    // falls back to the union of the whole old/new network influence bounds.
    bool haveDirty = false;
    glm::vec2 dirtyMin(0.0f), dirtyMax(0.0f);
    auto includeBounds = [&](bool oldNetwork, std::size_t index) {
        glm::vec2 mn, mx;
        const bool ok = oldNetwork
                            ? network_->featureInfluenceBounds(index, mn, mx)
                            : network->featureInfluenceBounds(index, mn, mx);
        if (!ok) return;
        if (!haveDirty) {
            dirtyMin = mn;
            dirtyMax = mx;
            haveDirty = true;
        } else {
            dirtyMin = glm::min(dirtyMin, mn);
            dirtyMax = glm::max(dirtyMax, mx);
        }
    };
    const bool sameCount =
        network_ && network_->featureCount() == network->featureCount();
    if (sameCount) {
        for (std::size_t i = 0; i < network->featureCount(); ++i) {
            if (network_->curveAt(i) == network->curveAt(i)) continue;
            includeBounds(true, i);
            includeBounds(false, i);
        }
    } else {
        glm::vec2 oldMin(0.0f), oldMax(0.0f), newMin(0.0f), newMax(0.0f);
        if (network_ && network_->networkInfluenceBounds(oldMin, oldMax)) {
            dirtyMin = oldMin;
            dirtyMax = oldMax;
            haveDirty = true;
        }
        if (network->networkInfluenceBounds(newMin, newMax)) {
            if (!haveDirty) {
                dirtyMin = newMin;
                dirtyMax = newMax;
                haveDirty = true;
            } else {
                dirtyMin = glm::min(dirtyMin, newMin);
                dirtyMax = glm::max(dirtyMax, newMax);
            }
        }
    }
    if (!haveDirty) {
        network_ = std::move(network);
        lastUpdatedNodes_ = 0;
        if (outUpdateMs) {
            *outUpdateMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - start).count();
        }
        return true;
    }
    const int c0 = std::clamp(
        static_cast<int>(std::floor((dirtyMin.x - min.x) / columnStep_)),
        0, gridWidth - 1);
    const int c1 = std::clamp(
        static_cast<int>(std::ceil((dirtyMax.x - min.x) / columnStep_)),
        0, gridWidth - 1);
    const int r0 = std::clamp(
        static_cast<int>(std::floor((dirtyMin.y - min.z) / columnStep_)),
        0, gridHeight - 1);
    const int r1 = std::clamp(
        static_cast<int>(std::ceil((dirtyMax.y - min.z) / columnStep_)),
        0, gridHeight - 1);
    network_ = std::move(network);
    std::size_t updated = 0;
    // Recompute only nodes in the dirty region against the new network.
    for (int row = r0; row <= r1; ++row) {
        const float z = min.z + static_cast<float>(row) * columnStep_;
        const std::size_t rowBase =
            static_cast<std::size_t>(row) *
            static_cast<std::size_t>(gridWidth);
        for (int col = c0; col <= c1; ++col) {
            const float x = min.x + static_cast<float>(col) * columnStep_;
            const std::size_t index = rowBase + static_cast<std::size_t>(col);
            heights[index] =
                evaluateSurfaceHeight(x, z, baseHeights_[index]);
            ++updated;
        }
    }
    lastUpdatedNodes_ = updated;
    const bool ok = grid_.replaceHeightsInRegion(
        std::move(heights), c0, r0, c1, r1);
    if (outUpdateMs) {
        *outUpdateMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count();
    }
    return ok;
}
