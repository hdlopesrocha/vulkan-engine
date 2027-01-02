#include "src/world/wildlife/ground/WildlifeHeightFunctionGroundProvider.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

std::uint64_t hashCombine(std::uint64_t h, std::uint64_t v) {
    h ^= v + 0x9E3779B97F4A7C15ull + (h << 6u) + (h >> 2u);
    return h;
}

std::uint64_t identityFor(const HeightFunction* p) {
    std::uint64_t v = static_cast<std::uint64_t>(
        reinterpret_cast<std::uintptr_t>(p));
    return hashCombine(0x48464944454e54ull, v);
}

} // namespace

WildlifeHeightFunctionGroundProvider::WildlifeHeightFunctionGroundProvider(
    std::shared_ptr<const HeightFunction> heightFunction,
    std::optional<BoundingBox> bounds, std::uint64_t revision,
    float normalSampleStepMeters)
    : heightFunction_(std::move(heightFunction)),
      bounds_(bounds),
      revision_(revision ? revision : 1u),
      surfaceIdentity_(identityFor(heightFunction_.get())),
      normalStep_(std::isfinite(normalSampleStepMeters) &&
                          normalSampleStepMeters > 1.0e-5f
                      ? normalSampleStepMeters : 0.10f) {}

WildlifeGroundSample WildlifeHeightFunctionGroundProvider::sampleGround(
    float worldX, float worldZ) const {
    WildlifeGroundSample out;
    if (!heightFunction_ || !std::isfinite(worldX) ||
        !std::isfinite(worldZ)) {
        out.status = WildlifeGroundStatus::InvalidQuery;
        return out;
    }
    if (bounds_) {
        const glm::vec3 mn = bounds_->getMin();
        const glm::vec3 mx = bounds_->getMax();
        if (worldX < mn.x || worldX > mx.x || worldZ < mn.z ||
            worldZ > mx.z) {
            out.status = WildlifeGroundStatus::OutOfBounds;
            return out;
        }
    }
    const float h = heightFunction_->getHeightAt(worldX, worldZ);
    const float hxp = heightFunction_->getHeightAt(worldX + normalStep_, worldZ);
    const float hxm = heightFunction_->getHeightAt(worldX - normalStep_, worldZ);
    const float hzp = heightFunction_->getHeightAt(worldX, worldZ + normalStep_);
    const float hzm = heightFunction_->getHeightAt(worldX, worldZ - normalStep_);
    if (!std::isfinite(h) || !std::isfinite(hxp) || !std::isfinite(hxm) ||
        !std::isfinite(hzp) || !std::isfinite(hzm)) {
        out.status = WildlifeGroundStatus::NoSurface;
        return out;
    }
    const float gx = (hxp - hxm) / (2.0f * normalStep_);
    const float gz = (hzp - hzm) / (2.0f * normalStep_);
    if (!std::isfinite(gx) || !std::isfinite(gz)) {
        out.status = WildlifeGroundStatus::InvalidSurface;
        return out;
    }
    const float len = std::sqrt(gx * gx + 1.0f + gz * gz);
    if (!(len > 1.0e-6f) || !std::isfinite(len)) {
        out.status = WildlifeGroundStatus::InvalidSurface;
        return out;
    }
    out.position = glm::vec3(worldX, h, worldZ);
    out.normal = glm::vec3(-gx / len, 1.0f / len, -gz / len);
    if (!std::isfinite(out.normal.x) || !std::isfinite(out.normal.y) ||
        !std::isfinite(out.normal.z) || out.normal.y <= 0.0f) {
        out.status = WildlifeGroundStatus::InvalidSurface;
        return out;
    }
    out.status = WildlifeGroundStatus::Valid;
    return out;
}
