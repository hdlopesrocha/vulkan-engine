#pragma once

#include <cstddef>
#include <span>

#include <glm/glm.hpp>

#include "src/core/planetary/PlanetaryFrameSystem.hpp"

// Camera-relative rendering frame: CPU retains authoritative double-precision
// astronomical positions while render-visible objects are translated relative
// to a selected local origin and converted to local float32 coordinates for the
// GPU. Updating the origin is a pure translation of the render frame; it never
// changes physical positions or orientations.
class PlanetaryRenderOrigin {
public:
    static constexpr double kBaseCellSizeMeters = 256.0;
    // Capping the adaptive cell at 2^6 * base keeps the camera within about
    // 8 km of the snapped origin even in deep space, which bounds local
    // float32 position error below ~1 mm at every journey stage. Rebasing in
    // fast interplanetary transit simply translates the render frame; CPU
    // physical coordinates never change.
    static constexpr double kMaxCellSizeMeters = kBaseCellSizeMeters * 64.0;

    PlanetaryRenderOrigin() = default;

    void reset();
    void setOriginAstronomical(const glm::dvec3& origin);
    bool hasValidOrigin() const;
    const glm::dvec3& originAstronomical() const { return origin_; }
    double cellSizeMeters() const { return cellSizeMeters_; }

    // Pure origin selection for the given camera and body states: power-of-two
    // grid snapped to the nearest cell around the camera, sized from the
    // distance to the nearest body surface.
    double selectCellSizeMeters(const glm::dvec3& cameraAstronomical,
                                const PlanetaryFrameSystem& frames) const;
    glm::dvec3 selectOriginForCamera(const glm::dvec3& cameraAstronomical,
                                     const PlanetaryFrameSystem& frames) const;
    // Stateful update with a 0.75-cell hysteresis band around the current
    // origin, preventing jitter and rapid origin changes at cell boundaries.
    bool updateForCamera(const glm::dvec3& cameraAstronomical,
                         const PlanetaryFrameSystem& frames);

    glm::dvec3 toCameraRelativeDouble(const glm::dvec3& astronomicalPosition) const;
    glm::vec3 toCameraRelativeFloat(const glm::dvec3& astronomicalPosition) const;
    glm::dvec3 fromCameraRelativeDouble(const glm::dvec3& localPosition) const;
    void transformVisiblePositions(std::span<const glm::dvec3> astronomicalPositions,
                                   std::span<glm::vec3> localPositionsOut) const;

private:
    glm::dvec3 origin_{0.0};
    double cellSizeMeters_ = kBaseCellSizeMeters;
    bool valid_ = false;
};
