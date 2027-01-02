#include "src/core/planetary/PlanetaryRenderOrigin.hpp"

#include <algorithm>
#include <cmath>

// Integer exponent cap matches PlanetaryRenderOrigin::kMaxCellSizeMeters
// (2^6 * 256 m = 16,384 m); keep the two in sync.

namespace {
bool finiteVec3(const glm::dvec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
} // namespace

void PlanetaryRenderOrigin::reset() {
    origin_ = glm::dvec3(0.0);
    cellSizeMeters_ = kBaseCellSizeMeters;
    valid_ = false;
}

void PlanetaryRenderOrigin::setOriginAstronomical(const glm::dvec3& origin) {
    if (!finiteVec3(origin)) {
        reset();
        return;
    }
    origin_ = origin;
    valid_ = true;
}

bool PlanetaryRenderOrigin::hasValidOrigin() const {
    return valid_ && finiteVec3(origin_) && std::isfinite(cellSizeMeters_) &&
           cellSizeMeters_ > 0.0;
}

double PlanetaryRenderOrigin::selectCellSizeMeters(
    const glm::dvec3& cameraAstronomical,
    const PlanetaryFrameSystem& frames) const {
    if (!finiteVec3(cameraAstronomical)) return kBaseCellSizeMeters;
    double nearestAltitude = 1.0e18;
    const CelestialBodyState* bodies[2] = {&frames.earth(), &frames.moon()};
    for (const CelestialBodyState* body : bodies) {
        if (!body || !body->isValid()) continue;
        const double centerDistance = glm::length(cameraAstronomical - body->centreAstronomical);
        nearestAltitude = std::min(nearestAltitude,
                                   std::max(0.0, centerDistance - body->radiusMeters));
    }
    if (!std::isfinite(nearestAltitude)) nearestAltitude = 0.0;
    const double relative = std::max(nearestAltitude, kBaseCellSizeMeters) /
                            kBaseCellSizeMeters;
    const int exponent = static_cast<int>(std::floor(std::log2(relative)));
    const int clamped = std::clamp(exponent, 0, 6);
    return std::min(kBaseCellSizeMeters * std::ldexp(1.0, clamped),
                    kMaxCellSizeMeters);
}

glm::dvec3 PlanetaryRenderOrigin::selectOriginForCamera(
    const glm::dvec3& cameraAstronomical,
    const PlanetaryFrameSystem& frames) const {
    if (!finiteVec3(cameraAstronomical)) return glm::dvec3(0.0);
    const double cell = selectCellSizeMeters(cameraAstronomical, frames);
    if (!std::isfinite(cell) || cell <= 0.0) return glm::dvec3(0.0);
    return glm::dvec3(std::floor(cameraAstronomical.x / cell + 0.5) * cell,
                      std::floor(cameraAstronomical.y / cell + 0.5) * cell,
                      std::floor(cameraAstronomical.z / cell + 0.5) * cell);
}

bool PlanetaryRenderOrigin::updateForCamera(
    const glm::dvec3& cameraAstronomical,
    const PlanetaryFrameSystem& frames) {
    if (!finiteVec3(cameraAstronomical)) {
        reset();
        return false;
    }
    const double cell = selectCellSizeMeters(cameraAstronomical, frames);
    if (!hasValidOrigin()) {
        origin_ = selectOriginForCamera(cameraAstronomical, frames);
        cellSizeMeters_ = cell;
        valid_ = finiteVec3(origin_) && std::isfinite(cellSizeMeters_) && cellSizeMeters_ > 0.0;
        return valid_;
    }
    cellSizeMeters_ = cell;
    const glm::dvec3 delta = glm::abs(cameraAstronomical - origin_);
    const double threshold = cell * 0.75;
    if (delta.x > threshold || delta.y > threshold || delta.z > threshold) {
        origin_ = selectOriginForCamera(cameraAstronomical, frames);
        valid_ = finiteVec3(origin_);
    }
    return valid_;
}

glm::dvec3 PlanetaryRenderOrigin::toCameraRelativeDouble(
    const glm::dvec3& astronomicalPosition) const {
    return astronomicalPosition - origin_;
}

glm::vec3 PlanetaryRenderOrigin::toCameraRelativeFloat(
    const glm::dvec3& astronomicalPosition) const {
    const glm::dvec3 local = toCameraRelativeDouble(astronomicalPosition);
    return glm::vec3(static_cast<float>(local.x),
                     static_cast<float>(local.y),
                     static_cast<float>(local.z));
}

glm::dvec3 PlanetaryRenderOrigin::fromCameraRelativeDouble(
    const glm::dvec3& localPosition) const {
    return origin_ + localPosition;
}

void PlanetaryRenderOrigin::transformVisiblePositions(
    std::span<const glm::dvec3> astronomicalPositions,
    std::span<glm::vec3> localPositionsOut) const {
    const std::size_t count = std::min(astronomicalPositions.size(),
                                       localPositionsOut.size());
    for (std::size_t i = 0; i < count; ++i) {
        localPositionsOut[i] = toCameraRelativeFloat(astronomicalPositions[i]);
    }
}
