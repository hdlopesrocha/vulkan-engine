#include "src/world/ecology/EcologicalRenderSnapshot.hpp"

#include <algorithm>
#include <cmath>
#include <type_traits>

namespace {
float clamp01(float v) {
    return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f;
}
} // namespace

bool EcologicalRenderSnapshot::cellCoords(float x, float z, int& col, int& row,
                                          float& tx, float& tz) const {
    if (!valid_ || cols_ < 2 || rows_ < 2 || !std::isfinite(x) ||
        !std::isfinite(z))
        return false;
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    const float cx = std::clamp(x, mn.x, mx.x);
    const float cz = std::clamp(z, mn.z, mx.z);
    const float gx = (cx - mn.x) / std::max(step_, 1.0e-4f);
    const float gz = (cz - mn.z) / std::max(step_, 1.0e-4f);
    col = std::clamp(static_cast<int>(std::floor(gx)), 0, cols_ - 2);
    row = std::clamp(static_cast<int>(std::floor(gz)), 0, rows_ - 2);
    tx = std::clamp(gx - static_cast<float>(col), 0.0f, 1.0f);
    tz = std::clamp(gz - static_cast<float>(row), 0.0f, 1.0f);
    return true;
}

float EcologicalRenderSnapshot::bilinear(const std::vector<float>& values,
                                         int col, int row, float tx,
                                         float tz) const {
    if (values.size() !=
        static_cast<std::size_t>(cols_) * static_cast<std::size_t>(rows_))
        return 0.0f;
    auto at = [&](int c, int r) {
        return values[static_cast<std::size_t>(r) *
                          static_cast<std::size_t>(cols_) +
                      static_cast<std::size_t>(c)];
    };
    const float a = at(col, row) * (1.0f - tx) + at(col + 1, row) * tx;
    const float b =
        at(col, row + 1) * (1.0f - tx) + at(col + 1, row + 1) * tx;
    return a * (1.0f - tz) + b * tz;
}

bool EcologicalRenderSnapshot::sampleTreeFamily(
    float x, float z, int treeFamily, EcosystemSpeciesSample& out) const {
    out = EcosystemSpeciesSample{};
    if (!valid_ || treeFamily < 0 || treeFamily > 2) return false;
    int col = 0, row = 0;
    float tx = 0.0f, tz = 0.0f;
    if (!cellCoords(x, z, col, row, tx, tz)) return false;
    const std::size_t cellCount =
        static_cast<std::size_t>(cols_) * static_cast<std::size_t>(rows_);
    if (treeDensity_.size() != cellCount * 3u) return false;
    const std::size_t offset =
        static_cast<std::size_t>(treeFamily) * cellCount;
    auto at = [&](const std::vector<float>& values, int c, int r) {
        return values[offset + static_cast<std::size_t>(r) *
                                  static_cast<std::size_t>(cols_) +
                        static_cast<std::size_t>(c)];
    };
    auto interp = [&](const std::vector<float>& values) {
        const float a = at(values, col, row) * (1.0f - tx) +
                        at(values, col + 1, row) * tx;
        const float b = at(values, col, row + 1) * (1.0f - tx) +
                        at(values, col + 1, row + 1) * tx;
        return a * (1.0f - tz) + b * tz;
    };
    const float density = clamp01(interp(treeDensity_));
    const float height = std::max(0.0f, interp(treeHeight_));
    if (!(density > 0.0f)) return true;
    out.valid = true;
    out.treeFamily = treeFamily;
    out.vegetationLayer = VegetationLayer::Tree;
    out.density = density;
    out.placementMultiplier = density;
    out.relativeSuitability = density;
    out.scaleMultiplier = std::clamp(0.55f + 0.55f * clamp01(height / 20.0f),
                                     0.45f, 1.35f);
    out.recommendedGeneration = height > 0.0f
        ? (height > 14.0f ? 2 : (height > 5.0f ? 1 : 0)) : 1;
    return true;
}

bool EcologicalRenderSnapshot::sampleGroundCover(
    float x, float z, EcosystemSpeciesSample& out) const {
    out = EcosystemSpeciesSample{};
    int col = 0, row = 0;
    float tx = 0.0f, tz = 0.0f;
    if (!cellCoords(x, z, col, row, tx, tz)) return false;
    const float density = clamp01(
        bilinear(groundCoverDensity_, col, row, tx, tz));
    const std::size_t cellCount =
        static_cast<std::size_t>(cols_) * static_cast<std::size_t>(rows_);
    if (groundTint_.size() == cellCount) {
        auto tintAt = [&](int c, int r) {
            return groundTint_[static_cast<std::size_t>(r) *
                                   static_cast<std::size_t>(cols_) +
                               static_cast<std::size_t>(c)];
        };
        const glm::vec3 a = tintAt(col, row) * (1.0f - tx) +
                            tintAt(col + 1, row) * tx;
        const glm::vec3 b = tintAt(col, row + 1) * (1.0f - tx) +
                            tintAt(col + 1, row + 1) * tx;
        out.foliageTint = a * (1.0f - tz) + b * tz;
    }
    const float light = std::clamp(
        bilinear(understoryLight_, col, row, tx, tz), 0.05f, 1.0f);
    const std::size_t cellIndex =
        static_cast<std::size_t>(row) * static_cast<std::size_t>(cols_) +
        static_cast<std::size_t>(col);
    if (groundSpecies_.size() == cellCount)
        out.speciesIndex = groundSpecies_[cellIndex];
    out.valid = true;
    out.vegetationLayer = VegetationLayer::Grass;
    out.structuralLayer = EcosystemStructuralLayer::Ground;
    out.density = density;
    out.placementMultiplier = density;
    out.relativeSuitability = density;
    (void)light;
    return true;
}

std::size_t EcologicalRenderSnapshot::memoryBytes() const {
    std::size_t bytes = sizeof(*this) + renderTrees_.capacity() *
                                             sizeof(EcologicalRenderTree);
    auto add = [&](const auto& v) {
        bytes += v.capacity() * sizeof(typename std::decay_t<decltype(v)>::value_type);
    };
    add(groundCoverDensity_);
    add(understoryLight_);
    add(groundTint_);
    add(groundSpecies_);
    add(treeDensity_);
    add(treeHeight_);
    add(treeHealth_);
    add(groundSpeciesMask_);
    return bytes;
}
