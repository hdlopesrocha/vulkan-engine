#pragma once

#include <cstdint>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

// Double-precision planetary surface coordinate with local-origin rebasing for
// stable float rendering at arbitrarily large distances.
class BotanicalPlanetaryCoordinate {
public:
    double latitudeDeg = 0.0;   // [-90, 90]
    double longitudeDeg = 0.0;  // wrapped [-180, 180]
    double elevationMeters = 0.0;
    double planetRadiusMeters = 6371000.0;

    BotanicalPlanetaryCoordinate() = default;
    BotanicalPlanetaryCoordinate(double latitude, double longitude,
                                 double elevation = 0.0,
                                 double planetRadius = 6371000.0);

    glm::dvec3 toEcef() const;
    static BotanicalPlanetaryCoordinate fromEcef(const glm::dvec3& ecef,
                                                 double planetRadius = 6371000.0);
    glm::dvec3 localOffsetFrom(
        const BotanicalPlanetaryCoordinate& origin) const;
    glm::dvec3 tangentFrameX() const;
    glm::dvec3 tangentFrameZ() const;
    // Extended multi-scale frame helpers; delegate to the shared core
    // geodetic implementation so there is one spherical surface model.
    glm::dmat3 tangentBasis() const;
    glm::dquat tangentOrientation() const;
    glm::dvec3 planetFixedFromTangent(const glm::dvec3& tangentOffset) const;
    glm::dvec3 tangentFromPlanetFixed(const glm::dvec3& planetFixed) const;
    double greatCircleDistanceMeters(
        const BotanicalPlanetaryCoordinate& other) const;
    std::uint64_t tileKey(int level) const;
    void normalize();
};
