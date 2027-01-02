#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/planetary/PlanetaryBodyId.hpp"
#include "src/core/planetary/PlanetaryGeodeticCoordinate.hpp"

// Persistent physical state of one celestial body in the common astronomical
// inertial frame: stable identity, physical radius, double body centre and
// explicit body-fixed orientation. orientation maps body-fixed axes/vectors to
// astronomical inertial axes; it is supplied by the scene/orbit owner (no
// independent ephemeris is invented here).
class CelestialBodyState {
public:
    PlanetaryBodyId id = PlanetaryBodyId::Earth;
    double radiusMeters = kEarthPhysicalRadiusMeters;
    glm::dvec3 centreAstronomical{0.0};
    glm::dquat bodyFixedToAstronomical{1.0, 0.0, 0.0, 0.0};

    static CelestialBodyState earth(const glm::dvec3& centre,
                                    const glm::dquat& orientation = {1.0, 0.0, 0.0, 0.0});
    static CelestialBodyState moon(const glm::dvec3& centre,
                                   const glm::dquat& orientation = {1.0, 0.0, 0.0, 0.0});

    bool isValid() const;
    CelestialBodyState normalized() const;

    glm::dquat astronomicalFromBodyFixedRotation() const;
    glm::dquat bodyFixedFromAstronomicalRotation() const;

    glm::dvec3 astronomicalFromBodyCentred(const glm::dvec3& bodyCentred) const;
    glm::dvec3 bodyCentredFromAstronomical(const glm::dvec3& astronomical) const;
    glm::dvec3 astronomicalFromBodyFixedPoint(const glm::dvec3& bodyFixedPoint) const;
    glm::dvec3 bodyFixedPointFromAstronomical(const glm::dvec3& astronomicalPoint) const;
    glm::dvec3 bodyCentredFromBodyFixedDirection(const glm::dvec3& bodyFixedDirection) const;
    glm::dvec3 bodyFixedFromBodyCentredDirection(const glm::dvec3& bodyCentredDirection) const;

    glm::dquat astronomicalFromBodyFixedOrientation(const glm::dquat& orientation) const;
    glm::dquat bodyFixedFromAstronomicalOrientation(const glm::dquat& orientation) const;

    glm::dvec3 astronomicalFromGeodetic(
        const PlanetaryGeodeticCoordinate& coordinate) const;
    PlanetaryGeodeticCoordinate geodeticFromAstronomical(
        const glm::dvec3& astronomicalPoint) const;
};
