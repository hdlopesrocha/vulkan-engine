#include "src/world/botanical/BotanicalPlanetaryCoordinate.hpp"

#include <algorithm>
#include <cmath>

namespace {
constexpr double kPi = 3.14159265358979323846;
double radians(double deg) { return deg * kPi / 180.0; }
double degrees(double rad) { return rad * 180.0 / kPi; }
double wrapLongitude(double lon) {
    lon = std::fmod(lon + 180.0, 360.0);
    if (lon < 0.0) lon += 360.0;
    return lon - 180.0;
}
std::uint64_t splitMix(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}
} // namespace

BotanicalPlanetaryCoordinate::BotanicalPlanetaryCoordinate(
    double latitude, double longitude, double elevation, double planetRadius)
    : latitudeDeg(latitude),
      longitudeDeg(wrapLongitude(longitude)),
      elevationMeters(elevation),
      planetRadiusMeters(std::max(1.0, planetRadius)) {
    normalize();
}

void BotanicalPlanetaryCoordinate::normalize() {
    latitudeDeg = std::clamp(latitudeDeg, -90.0, 90.0);
    longitudeDeg = wrapLongitude(longitudeDeg);
    if (!std::isfinite(elevationMeters)) elevationMeters = 0.0;
    if (!std::isfinite(planetRadiusMeters) || planetRadiusMeters < 1.0)
        planetRadiusMeters = 6371000.0;
}

glm::dvec3 BotanicalPlanetaryCoordinate::toEcef() const {
    const double lat = radians(latitudeDeg);
    const double lon = radians(longitudeDeg);
    const double r = planetRadiusMeters + elevationMeters;
    const double cl = std::cos(lat);
    return glm::dvec3(r * cl * std::cos(lon), r * std::sin(lat),
                      r * cl * std::sin(lon));
}

BotanicalPlanetaryCoordinate BotanicalPlanetaryCoordinate::fromEcef(
    const glm::dvec3& ecef, double planetRadius) {
    const double radius = std::max(1.0, planetRadius);
    const double r = glm::length(ecef);
    BotanicalPlanetaryCoordinate c;
    if (r <= 1e-9) return c;
    c.latitudeDeg = degrees(std::asin(std::clamp(ecef.y / r, -1.0, 1.0)));
    c.longitudeDeg = degrees(std::atan2(ecef.z, ecef.x));
    c.elevationMeters = r - radius;
    c.planetRadiusMeters = radius;
    c.normalize();
    return c;
}

glm::dvec3 BotanicalPlanetaryCoordinate::localOffsetFrom(
    const BotanicalPlanetaryCoordinate& origin) const {
    // Exact ECEF difference is evaluated in double precision before the caller
    // converts to camera-relative float coordinates; no catastrophic
    // subtraction in float occurs at planetary radii.
    return toEcef() - origin.toEcef();
}

glm::dvec3 BotanicalPlanetaryCoordinate::tangentFrameX() const {
    const double lon = radians(longitudeDeg);
    return glm::dvec3(-std::sin(lon), 0.0, std::cos(lon));
}

glm::dvec3 BotanicalPlanetaryCoordinate::tangentFrameZ() const {
    const double lat = radians(latitudeDeg);
    const double lon = radians(longitudeDeg);
    return glm::dvec3(-std::sin(lat) * std::cos(lon), std::cos(lat),
                      -std::sin(lat) * std::sin(lon));
}

double BotanicalPlanetaryCoordinate::greatCircleDistanceMeters(
    const BotanicalPlanetaryCoordinate& other) const {
    const double lat1 = radians(latitudeDeg);
    const double lat2 = radians(other.latitudeDeg);
    const double dLat = lat2 - lat1;
    const double dLon = radians(other.longitudeDeg - longitudeDeg);
    const double s1 = std::sin(dLat * 0.5);
    const double s2 = std::sin(dLon * 0.5);
    double a = s1 * s1 + std::cos(lat1) * std::cos(lat2) * s2 * s2;
    a = std::clamp(a, 0.0, 1.0);
    const double radius = 0.5 * (planetRadiusMeters +
                                 other.planetRadiusMeters + elevationMeters +
                                 other.elevationMeters);
    return 2.0 * radius * std::asin(std::sqrt(a));
}

std::uint64_t BotanicalPlanetaryCoordinate::tileKey(int level) const {
    const double scale = static_cast<double>(1 << std::clamp(level, 0, 16));
    const double x = (longitudeDeg + 180.0) / 360.0 * scale;
    const int ix = static_cast<int>(std::floor(x));
    const double y = (90.0 - latitudeDeg) / 180.0 * scale;
    const int iy = static_cast<int>(std::floor(y));
    return splitMix(static_cast<std::uint64_t>(static_cast<std::uint32_t>(ix)) ^
                    (static_cast<std::uint64_t>(static_cast<std::uint32_t>(iy)) << 32));
}
