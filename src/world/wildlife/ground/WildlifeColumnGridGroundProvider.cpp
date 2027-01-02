#include "src/world/wildlife/ground/WildlifeColumnGridGroundProvider.hpp"

#include <cmath>

namespace {

std::uint64_t hashCombine(std::uint64_t h, std::uint64_t v) {
    h ^= v + 0x9E3779B97F4A7C15ull + (h << 6u) + (h >> 2u);
    return h;
}

} // namespace

WildlifeColumnGridGroundProvider::WildlifeColumnGridGroundProvider(
    std::shared_ptr<const TerrainColumnGrid> grid,
    std::optional<BoundingBox> bounds, std::uint64_t revision,
    float normalSampleStepMeters)
    : grid_(std::move(grid)),
      bounds_(bounds),
      revision_(revision ? revision : 1u),
      normalStep_(std::isfinite(normalSampleStepMeters) &&
                          normalSampleStepMeters > 1.0e-5f
                      ? normalSampleStepMeters : 0.10f) {
    surfaceIdentity_ = hashCombine(
        0x434f4c554d4e4752ull,
        static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(grid_.get())));
}

WildlifeGroundSample WildlifeColumnGridGroundProvider::sampleGround(
    float worldX, float worldZ) const {
    WildlifeGroundSample out;
    if (!grid_ || !std::isfinite(worldX) || !std::isfinite(worldZ)) {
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
    float h = 0.0f, hxp = 0.0f, hxm = 0.0f, hzp = 0.0f, hzm = 0.0f;
    if (!grid_->heightAt(worldX, worldZ, h) ||
        !grid_->heightAt(worldX + normalStep_, worldZ, hxp) ||
        !grid_->heightAt(worldX - normalStep_, worldZ, hxm) ||
        !grid_->heightAt(worldX, worldZ + normalStep_, hzp) ||
        !grid_->heightAt(worldX, worldZ - normalStep_, hzm)) {
        out.status = WildlifeGroundStatus::OutOfBounds;
        return out;
    }
    if (!std::isfinite(h) || !std::isfinite(hxp) || !std::isfinite(hxm) ||
        !std::isfinite(hzp) || !std::isfinite(hzm)) {
        out.status = WildlifeGroundStatus::NoSurface;
        return out;
    }
    const float gx = (hxp - hxm) / (2.0f * normalStep_);
    const float gz = (hzp - hzm) / (2.0f * normalStep_);
    const float len = std::sqrt(gx * gx + 1.0f + gz * gz);
    if (!(len > 1.0e-6f) || !std::isfinite(len)) {
        out.status = WildlifeGroundStatus::InvalidSurface;
        return out;
    }
    out.position = glm::vec3(worldX, h, worldZ);
    out.normal = glm::vec3(-gx / len, 1.0f / len, -gz / len);
    out.status = WildlifeGroundStatus::Valid;
    return out;
}
