#pragma once

#include "src/core/planetary/PlanetaryBodyId.hpp"
#include "src/core/planetary/PlanetaryGeodeticCoordinate.hpp"

// Identifies a surface location whose local tangent frame (east, up, north)
// is used by the LocalTangent reference frame. The origin is the surface
// point itself (including its elevation).
class PlanetaryTangentAnchor {
public:
    PlanetaryBodyId body = PlanetaryBodyId::Earth;
    PlanetaryGeodeticCoordinate coordinate;

    PlanetaryTangentAnchor() = default;
    PlanetaryTangentAnchor(PlanetaryBodyId bodyId,
                           const PlanetaryGeodeticCoordinate& geodetic)
        : body(bodyId), coordinate(geodetic) {}

    bool isValid() const {
        return coordinate.isValid() && coordinate.planetRadiusMeters >= 1.0 &&
               (body == PlanetaryBodyId::Earth || body == PlanetaryBodyId::Moon);
    }
    bool operator==(const PlanetaryTangentAnchor& other) const {
        return body == other.body &&
               coordinate.latitudeDeg == other.coordinate.latitudeDeg &&
               coordinate.longitudeDeg == other.coordinate.longitudeDeg &&
               coordinate.elevationMeters == other.coordinate.elevationMeters &&
               coordinate.planetRadiusMeters == other.coordinate.planetRadiusMeters;
    }
};
