#include "src/core/planetary/CelestialBodyState.hpp"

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
} // namespace

CelestialBodyState CelestialBodyState::earth(const glm::dvec3& centre,
                                             const glm::dquat& orientation) {
    CelestialBodyState out;
    out.id = PlanetaryBodyId::Earth;
    out.radiusMeters = kEarthPhysicalRadiusMeters;
    out.centreAstronomical = centre;
    out.bodyFixedToAstronomical = orientation;
    return out.normalized();
}

CelestialBodyState CelestialBodyState::moon(const glm::dvec3& centre,
                                            const glm::dquat& orientation) {
    CelestialBodyState out;
    out.id = PlanetaryBodyId::Moon;
    out.radiusMeters = kMoonPhysicalRadiusMeters;
    out.centreAstronomical = centre;
    out.bodyFixedToAstronomical = orientation;
    return out.normalized();
}

bool CelestialBodyState::isValid() const {
    if (!finiteVec3(centreAstronomical) || !finiteQuat(bodyFixedToAstronomical))
        return false;
    if (!std::isfinite(radiusMeters) || radiusMeters <= 0.0) return false;
    const double norm = std::sqrt(bodyFixedToAstronomical.w * bodyFixedToAstronomical.w +
                                  bodyFixedToAstronomical.x * bodyFixedToAstronomical.x +
                                  bodyFixedToAstronomical.y * bodyFixedToAstronomical.y +
                                  bodyFixedToAstronomical.z * bodyFixedToAstronomical.z);
    return std::isfinite(norm) && norm > 0.0 && std::fabs(norm - 1.0) <= 1e-9;
}

CelestialBodyState CelestialBodyState::normalized() const {
    CelestialBodyState out = *this;
    out.radiusMeters = (std::isfinite(out.radiusMeters) && out.radiusMeters > 0.0)
        ? out.radiusMeters
        : (out.id == PlanetaryBodyId::Moon ? kMoonPhysicalRadiusMeters
                                           : kEarthPhysicalRadiusMeters);
    if (!finiteVec3(out.centreAstronomical)) out.centreAstronomical = glm::dvec3(0.0);
    const double norm = glm::length(out.bodyFixedToAstronomical);
    if (!std::isfinite(norm) || norm <= 1e-12)
        out.bodyFixedToAstronomical = glm::dquat(1.0, 0.0, 0.0, 0.0);
    else
        out.bodyFixedToAstronomical /= norm;
    return out;
}

glm::dquat CelestialBodyState::astronomicalFromBodyFixedRotation() const {
    return bodyFixedToAstronomical;
}

glm::dquat CelestialBodyState::bodyFixedFromAstronomicalRotation() const {
    return glm::conjugate(bodyFixedToAstronomical);
}

glm::dvec3 CelestialBodyState::astronomicalFromBodyCentred(
    const glm::dvec3& bodyCentred) const {
    return centreAstronomical + bodyCentred;
}

glm::dvec3 CelestialBodyState::bodyCentredFromAstronomical(
    const glm::dvec3& astronomical) const {
    return astronomical - centreAstronomical;
}

glm::dvec3 CelestialBodyState::astronomicalFromBodyFixedPoint(
    const glm::dvec3& bodyFixedPoint) const {
    return centreAstronomical + glm::rotate(bodyFixedToAstronomical, bodyFixedPoint);
}

glm::dvec3 CelestialBodyState::bodyFixedPointFromAstronomical(
    const glm::dvec3& astronomicalPoint) const {
    return glm::rotate(glm::conjugate(bodyFixedToAstronomical),
                       astronomicalPoint - centreAstronomical);
}

glm::dvec3 CelestialBodyState::bodyCentredFromBodyFixedDirection(
    const glm::dvec3& bodyFixedDirection) const {
    return glm::rotate(bodyFixedToAstronomical, bodyFixedDirection);
}

glm::dvec3 CelestialBodyState::bodyFixedFromBodyCentredDirection(
    const glm::dvec3& bodyCentredDirection) const {
    return glm::rotate(glm::conjugate(bodyFixedToAstronomical),
                       bodyCentredDirection);
}

glm::dquat CelestialBodyState::astronomicalFromBodyFixedOrientation(
    const glm::dquat& orientation) const {
    return glm::normalize(bodyFixedToAstronomical * orientation);
}

glm::dquat CelestialBodyState::bodyFixedFromAstronomicalOrientation(
    const glm::dquat& orientation) const {
    return glm::normalize(glm::conjugate(bodyFixedToAstronomical) * orientation);
}

glm::dvec3 CelestialBodyState::astronomicalFromGeodetic(
    const PlanetaryGeodeticCoordinate& coordinate) const {
    return astronomicalFromBodyFixedPoint(coordinate.toPlanetFixed());
}

PlanetaryGeodeticCoordinate CelestialBodyState::geodeticFromAstronomical(
    const glm::dvec3& astronomicalPoint) const {
    return PlanetaryGeodeticCoordinate::fromPlanetFixed(
        bodyFixedPointFromAstronomical(astronomicalPoint), radiusMeters);
}
