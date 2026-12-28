#include "src/world/linear/RoadPaintBrush.hpp"

#include <cmath>
#include <cstdint>

#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/linear/LinearFeatureMaterialResolver.hpp"

namespace {

std::uint64_t mix64(std::uint64_t value) {
    value += 0x9e3779b97f4a7c15ull;
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebull;
    return value ^ (value >> 31);
}

std::uint64_t positionSeed(const glm::vec3& p) {
    const auto qx = static_cast<std::int64_t>(std::floor(p.x * 4.0f));
    const auto qy = static_cast<std::int64_t>(std::floor(p.y * 4.0f));
    const auto qz = static_cast<std::int64_t>(std::floor(p.z * 4.0f));
    return mix64(static_cast<std::uint64_t>(qx) * 73856093ull ^
                 static_cast<std::uint64_t>(qy) * 19349663ull ^
                 static_cast<std::uint64_t>(qz) * 83492791ull);
}

} // namespace

RoadPaintBrush::RoadPaintBrush(const BrushPainter& baseBrush,
                               const LinearFeatureNetwork& network,
                               const EnvironmentalField* environmentField)
    : base_(baseBrush), network_(network), environment_(environmentField) {}

int RoadPaintBrush::paint(const OctreeNode& o) const {
    return base_.paint(o);
}

int RoadPaintBrush::paint(const OctreeNode& o,
                          const glm::vec3& nodeCenter) const {
    LinearFeatureHit hit;
    if (!network_.valid() ||
        !network_.closestPoint(nodeCenter.x, nodeCenter.z, hit) ||
        !hit.insideShoulder) {
        return base_.paint(o, nodeCenter);
    }
    const LinearFeature* feature = network_.featureAt(hit.featureIndex);
    if (feature == nullptr) return base_.paint(o, nodeCenter);

    EnvironmentFieldSample environmentSample;
    const EnvironmentFieldSample* envPtr = nullptr;
    if (environment_ && environment_->valid() &&
        environment_->sample(nodeCenter.x, nodeCenter.z,
                             EnvironmentProperty::GeologicalClass |
                                 EnvironmentProperty::RockExposure |
                                 EnvironmentProperty::SoilClass |
                                 EnvironmentProperty::SoilDepth,
                             environmentSample)) {
        envPtr = &environmentSample;
    }

    const std::uint64_t seed =
        positionSeed(nodeCenter) ^ feature->id ^
        static_cast<std::uint64_t>(hit.featureIndex * 0x9e3779b9u);
    const float halfWidth = hit.width * 0.5f;
    if (hit.insideRoad) {
        return LinearFeatureMaterialResolver::resolveSurface(
            feature->style.surface, envPtr, seed);
    }
    // Inner shoulder gets a compacted/gravel verge; outer shoulder falls back
    // to the original terrain brush for natural material transitions.
    const float shoulderInner =
        halfWidth + hit.shoulderWidth * 0.55f;
    if (hit.absLateral <= shoulderInner) {
        return LinearFeatureMaterialResolver::resolveShoulder(
            feature->style.surface, envPtr, seed);
    }
    return base_.paint(o, nodeCenter);
}

glm::vec3 RoadPaintBrush::paintHSV(const OctreeNode& o) const {
    return base_.paintHSV(o);
}
