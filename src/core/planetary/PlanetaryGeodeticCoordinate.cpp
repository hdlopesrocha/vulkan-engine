#include "src/core/planetary/PlanetaryGeodeticCoordinate.hpp"

#include <algorithm>
#include <cmath>

#include <glm/gtc/quaternion.hpp>

PlanetaryGeodeticCoordinate::PlanetaryGeodeticCoordinate(
    double latitude, double longitude, double elevation, double planetRadius)
    : latitudeDeg(latitude),
      longitudeDeg(longitude),
      elevationMeters(elevation),
      planetRadiusMeters(planetRadius) {
    normalize();
}

namespace {
constexpr double kPi = 3.14159265358979323846;
double radians(double degrees) { return degrees * kPi / 180.0; }
double degrees(double radians) { return radians * 180.0 / kPi; }
double wrapLongitude(double longitude) {
    if (!std::isfinite(longitude)) return 0.0;
    longitude = std::fmod(longitude + 180.0, 360.0);
    if (longitude < 0.0) longitude += 360.0;
    return longitude - 180.0;
}
} // namespace

void PlanetaryGeodeticCoordinate::normalize() {
    if (!std::isfinite(latitudeDeg)) latitudeDeg = 0.0;
    if (!std::isfinite(longitudeDeg)) longitudeDeg = 0.0;
    if (!std::isfinite(elevationMeters)) elevationMeters = 0.0;
    if (!std::isfinite(planetRadiusMeters) || planetRadiusMeters < 1.0)
        planetRadiusMeters = kEarthPhysicalRadiusMeters;
    latitudeDeg = std::clamp(latitudeDeg, -90.0, 90.0);
    longitudeDeg = wrapLongitude(longitudeDeg);
}

bool PlanetaryGeodeticCoordinate::isValid() const {
    return std::isfinite(latitudeDeg) && std::isfinite(longitudeDeg) &&
           std::isfinite(elevationMeters) && std::isfinite(planetRadiusMeters) &&
           latitudeDeg >= -90.0 && latitudeDeg <= 90.0 &&
           longitudeDeg >= -180.0 && longitudeDeg <= 180.0 &&
           planetRadiusMeters >= 1.0;
}

glm::dvec3 PlanetaryGeodeticCoordinate::toPlanetFixed() const {
    const double lat = radians(latitudeDeg);
    const double lon = radians(longitudeDeg);
    const double radius = planetRadiusMeters + elevationMeters;
    const double cosLat = std::cos(lat);
    return glm::dvec3(radius * cosLat * std::cos(lon),
                      radius * std::sin(lat),
                      radius * cosLat * std::sin(lon));
}

PlanetaryGeodeticCoordinate PlanetaryGeodeticCoordinate::fromPlanetFixed(
    const glm::dvec3& planetFixed, double planetRadius) {
    const double radius = (std::isfinite(planetRadius) && planetRadius >= 1.0)
        ? planetRadius : kEarthPhysicalRadiusMeters;
    const double r = glm::length(planetFixed);
    PlanetaryGeodeticCoordinate out;
    out.planetRadiusMeters = radius;
    if (!std::isfinite(r) || r <= 1e-9) {
        out.elevationMeters = -radius;
        out.latitudeDeg = 0.0;
        out.longitudeDeg = 0.0;
        return out;
    }
    out.latitudeDeg = degrees(std::asin(std::clamp(planetFixed.y / r, -1.0, 1.0)));
    out.longitudeDeg = std::isfinite(planetFixed.x) && std::isfinite(planetFixed.z)
        ? degrees(std::atan2(planetFixed.z, planetFixed.x)) : 0.0;
    out.elevationMeters = r - radius;
    out.normalize();
    return out;
}

glm::dmat3 PlanetaryGeodeticCoordinate::tangentBasis() const {
    const double lat = radians(latitudeDeg);
    const double lon = radians(longitudeDeg);
    const double sinLat = std::sin(lat);
    const double cosLat = std::cos(lat);
    const double sinLon = std::sin(lon);
    const double cosLon = std::cos(lon);
    const glm::dvec3 east(-sinLon, 0.0, cosLon);
    const glm::dvec3 up(cosLat * cosLon, sinLat, cosLat * sinLon);
    const glm::dvec3 north(-sinLat * cosLon, cosLat, -sinLat * sinLon);
    return glm::dmat3(east, up, north);
}

glm::dquat PlanetaryGeodeticCoordinate::tangentOrientation() const {
    return glm::normalize(glm::quat_cast(tangentBasis()));
}

glm::dvec3 PlanetaryGeodeticCoordinate::planetFixedFromTangent(
    const glm::dvec3& tangentOffset) const {
    return toPlanetFixed() + tangentBasis() * tangentOffset;
}

glm::dvec3 PlanetaryGeodeticCoordinate::tangentFromPlanetFixed(
    const glm::dvec3& planetFixed) const {
    return glm::transpose(tangentBasis()) * (planetFixed - toPlanetFixed());
}
