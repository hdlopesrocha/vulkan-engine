#include "src/geometry/geodata/UtmProjection.hpp"

#include <cmath>

#include <glm/gtc/constants.hpp>

namespace utm {

glm::dvec2 forward(double latitude, double longitude, int zone) {
    constexpr double a = 6378137.0;
    constexpr double f = 1.0 / 298.257223563;
    constexpr double k0 = 0.9996;
    constexpr double falseEasting = 500000.0;
    const double e2 = f * (2.0 - f);
    const double ep2 = e2 / (1.0 - e2);

    const double phi = glm::radians(latitude);
    const double lam = glm::radians(longitude);
    const double lon0 =
        glm::radians((static_cast<double>(zone) - 1.0) * 6.0 - 180.0 + 3.0);

    const double sinPhi = std::sin(phi);
    const double cosPhi = std::cos(phi);
    const double tanPhi = std::tan(phi);
    const double n = a / std::sqrt(1.0 - e2 * sinPhi * sinPhi);
    const double t = tanPhi * tanPhi;
    const double c = ep2 * cosPhi * cosPhi;
    const double aa = cosPhi * (lam - lon0);

    const double m = a * (
        (1.0 - e2 / 4.0 - 3.0 * e2 * e2 / 64.0 - 5.0 * e2 * e2 * e2 / 256.0) * phi
        - (3.0 * e2 / 8.0 + 3.0 * e2 * e2 / 32.0 +
           45.0 * e2 * e2 * e2 / 1024.0) * std::sin(2.0 * phi)
        + (15.0 * e2 * e2 / 256.0 + 45.0 * e2 * e2 * e2 / 1024.0) *
              std::sin(4.0 * phi)
        - (35.0 * e2 * e2 * e2 / 3072.0) * std::sin(6.0 * phi));

    const double easting = falseEasting + k0 * n * (
        aa + (1.0 - t + c) * aa * aa * aa / 6.0 +
        (5.0 - 18.0 * t + t * t + 72.0 * c - 58.0 * ep2) *
            aa * aa * aa * aa * aa / 120.0);
    const double northing = k0 * (m + n * tanPhi * (
        aa * aa / 2.0 +
        (5.0 - t + 9.0 * c + 4.0 * c * c) * aa * aa * aa * aa / 24.0 +
        (61.0 - 58.0 * t + t * t + 600.0 * c - 330.0 * ep2) *
            aa * aa * aa * aa * aa * aa / 720.0));
    return glm::dvec2(easting, northing);
}

}  // namespace utm
