#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/planetary/PlanetaryBodyId.hpp"

// Double-precision spherical geodetic coordinate and body-fixed tangent frame.
// Latitude is measured from the equatorial plane, longitude is wrapped to
// [-180, 180] degrees, elevation is metres above planetRadiusMeters. The
// body-fixed axes match the existing engine/botanical convention: +Y is the
// spin axis, +X is longitude 0 and +Z is longitude +90 degrees. The local
// tangent basis is right-handed with columns [east, up, north] in body-fixed
// coordinates, so local (x, y, z) = (east, up, north) metres.
class PlanetaryGeodeticCoordinate {
public:
    double latitudeDeg = 0.0;
    double longitudeDeg = 0.0;
    double elevationMeters = 0.0;
    double planetRadiusMeters = kEarthPhysicalRadiusMeters;

    PlanetaryGeodeticCoordinate() = default;
    PlanetaryGeodeticCoordinate(double latitude, double longitude,
                                double elevation = 0.0,
                                double planetRadius = kEarthPhysicalRadiusMeters);

    void normalize();
    bool isValid() const;

    glm::dvec3 toPlanetFixed() const;
    static PlanetaryGeodeticCoordinate fromPlanetFixed(
        const glm::dvec3& planetFixed, double planetRadius);
    glm::dmat3 tangentBasis() const;
    glm::dquat tangentOrientation() const;
    glm::dvec3 planetFixedFromTangent(const glm::dvec3& tangentOffset) const;
    glm::dvec3 tangentFromPlanetFixed(const glm::dvec3& planetFixed) const;
};
