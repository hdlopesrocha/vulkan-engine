#include "src/world/planetary/EarthPlanetaryBody.hpp"

#include <cmath>

#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

namespace {

bool finiteVec3(const glm::dvec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool finiteQuat(const glm::dquat& q) {
    return std::isfinite(q.w) && std::isfinite(q.x) &&
           std::isfinite(q.y) && std::isfinite(q.z);
}

glm::dquat normalizedOrIdentity(const glm::dquat& q) {
    if (!finiteQuat(q)) return glm::dquat(1.0, 0.0, 0.0, 0.0);
    const double n = std::sqrt(q.w * q.w + q.x * q.x +
                               q.y * q.y + q.z * q.z);
    if (!std::isfinite(n) || n < 1.0e-9) return glm::dquat(1.0, 0.0, 0.0, 0.0);
    return q / n;
}

glm::dquat spinQuaternion(double angleRad) {
    if (!std::isfinite(angleRad)) return glm::dquat(1.0, 0.0, 0.0, 0.0);
    return glm::angleAxis(angleRad, glm::dvec3(0.0, 1.0, 0.0));
}

} // namespace

EarthPlanetaryBody::EarthPlanetaryBody() : EarthPlanetaryBody(EarthTerrainParameters{}) {}

EarthPlanetaryBody::EarthPlanetaryBody(const EarthTerrainParameters& parameters)
    : parameters_(parameters),
      global_(parameters),
      state_(CelestialBodyState::earth(glm::dvec3(0.0))) {
    std::string error;
    if (!parameters_.isValid(&error)) {
        parameters_ = EarthTerrainParameters{};
        global_ = EarthGlobalRepresentation(parameters_);
    }
    baseOrientation_ = glm::dquat(1.0, 0.0, 0.0, 0.0);
    state_.bodyFixedToAstronomical = baseOrientation_;
    state_.radiusMeters = kEarthPhysicalRadiusMeters;
    state_.id = PlanetaryBodyId::Earth;
}

void EarthPlanetaryBody::syncStateOrientation() {
    state_.bodyFixedToAstronomical = orientationAtTime(0.0);
    state_.id = PlanetaryBodyId::Earth;
    state_.radiusMeters = kEarthPhysicalRadiusMeters;
}

void EarthPlanetaryBody::setBodyState(const CelestialBodyState& state) {
    if (!state.isValid()) return;
    if (state.id != PlanetaryBodyId::Earth) return;
    if (std::fabs(state.radiusMeters - kEarthPhysicalRadiusMeters) > 1.0)
        return;
    state_ = state;
    state_.id = PlanetaryBodyId::Earth;
    state_.radiusMeters = kEarthPhysicalRadiusMeters;
    baseOrientation_ = normalizedOrIdentity(state.bodyFixedToAstronomical);
    spinAngleRad_ = 0.0;
    syncStateOrientation();
}

void EarthPlanetaryBody::setCentreAstronomical(const glm::dvec3& centre) {
    if (!finiteVec3(centre)) return;
    state_.centreAstronomical = centre;
}

void EarthPlanetaryBody::setOrientation(
    const glm::dquat& baseBodyFixedToAstronomical) {
    if (!finiteQuat(baseBodyFixedToAstronomical)) return;
    baseOrientation_ = normalizedOrIdentity(baseBodyFixedToAstronomical);
    spinAngleRad_ = 0.0;
    syncStateOrientation();
}

void EarthPlanetaryBody::setRotationState(double angleRad,
                                          double rateRadPerSec) {
    if (std::isfinite(angleRad)) spinAngleRad_ = angleRad;
    if (std::isfinite(rateRadPerSec)) rotationRateRadPerSec_ = rateRadPerSec;
    syncStateOrientation();
}

void EarthPlanetaryBody::setRotationAngle(double angleRad) {
    if (!std::isfinite(angleRad)) return;
    spinAngleRad_ = angleRad;
    syncStateOrientation();
}

void EarthPlanetaryBody::setRotationRate(double rateRadPerSec) {
    if (!std::isfinite(rateRadPerSec)) return;
    rotationRateRadPerSec_ = rateRadPerSec;
}

void EarthPlanetaryBody::advanceRotation(double deltaSeconds) {
    if (!std::isfinite(deltaSeconds)) return;
    spinAngleRad_ += rotationRateRadPerSec_ * deltaSeconds;
    syncStateOrientation();
}

glm::dquat EarthPlanetaryBody::orientationAtTime(double seconds) const {
    if (!std::isfinite(seconds)) seconds = 0.0;
    return normalizedOrIdentity(
        baseOrientation_ *
        spinQuaternion(spinAngleRad_ + rotationRateRadPerSec_ * seconds));
}

CelestialBodyState EarthPlanetaryBody::bodyStateAtTime(double seconds) const {
    CelestialBodyState state = state_;
    state.bodyFixedToAstronomical = orientationAtTime(seconds);
    return state;
}

PlanetaryRigidTransform
EarthPlanetaryBody::planetFixedToAstronomical() const {
    return PlanetaryRigidTransform::fromPositionRotation(
        state_.centreAstronomical, state_.bodyFixedToAstronomical);
}

PlanetaryRigidTransform
EarthPlanetaryBody::astronomicalToPlanetFixed() const {
    return planetFixedToAstronomical().inverse();
}

glm::dvec3 EarthPlanetaryBody::astronomicalPointFromPlanetFixed(
    const glm::dvec3& fixed) const {
    return planetFixedToAstronomical().transformPoint(fixed);
}

glm::dvec3 EarthPlanetaryBody::planetFixedPointFromAstronomical(
    const glm::dvec3& astro) const {
    return astronomicalToPlanetFixed().transformPoint(astro);
}

glm::dquat EarthPlanetaryBody::astronomicalOrientationFromPlanetFixed(
    const glm::dquat& fixedOrientation) const {
    return planetFixedToAstronomical().transformOrientation(fixedOrientation);
}

glm::dquat EarthPlanetaryBody::planetFixedOrientationFromAstronomical(
    const glm::dquat& astroOrientation) const {
    return planetFixedToAstronomical().inverseTransformOrientation(
        astroOrientation);
}

glm::dvec3 EarthPlanetaryBody::astronomicalPointFromGeodetic(
    const PlanetaryGeodeticCoordinate& coordinate) const {
    PlanetaryGeodeticCoordinate normalized = coordinate;
    if (!normalized.isValid()) normalized.normalize();
    if (std::fabs(normalized.planetRadiusMeters -
                  kEarthPhysicalRadiusMeters) > 1.0)
        normalized.planetRadiusMeters = kEarthPhysicalRadiusMeters;
    return astronomicalPointFromPlanetFixed(normalized.toPlanetFixed());
}

PlanetaryGeodeticCoordinate EarthPlanetaryBody::geodeticFromAstronomical(
    const glm::dvec3& astronomicalPoint) const {
    return geodeticFromPlanetFixed(
        planetFixedPointFromAstronomical(astronomicalPoint));
}

PlanetaryGeodeticCoordinate EarthPlanetaryBody::geodeticFromPlanetFixed(
    const glm::dvec3& planetFixedPoint) const {
    return PlanetaryGeodeticCoordinate::fromPlanetFixed(
        planetFixedPoint, kEarthPhysicalRadiusMeters);
}
