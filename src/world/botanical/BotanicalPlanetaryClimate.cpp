#include "src/world/botanical/BotanicalPlanetaryClimate.hpp"

#include <algorithm>
#include <cmath>

namespace {
constexpr double kPi = 3.14159265358979323846;

float smoothNoiseSphere(double x, double y, double z, double seed) {
    // Continuous band-limited functions on the unit sphere; no seam at ±180.
    const double n =
        0.5 * std::sin(x * 3.1 + z * 2.3 + seed) *
            std::cos(y * 2.7 - seed * 0.7) +
        0.3 * std::sin(y * 5.3 + x * 1.9 + seed * 1.7) *
            std::cos(z * 4.7 + seed * 0.3) +
        0.2 * std::cos(x * 8.1 - y * 5.2 + z * 6.3 + seed * 2.1);
    return static_cast<float>(0.5 + 0.5 * n);
}
} // namespace

BotanicalHabitatSample BotanicalPlanetaryClimate::habitatAt(
    double latitudeDeg, double longitudeDeg, double elevationMeters) const {
    BotanicalHabitatSample h;
    const double lat = latitudeDeg * kPi / 180.0;
    const double lon = (longitudeDeg + rotationPhaseDeg) * kPi / 180.0;
    const double cl = std::cos(lat);
    const double x = cl * std::cos(lon);
    const double y = std::sin(lat);
    const double z = cl * std::sin(lon);
    const float latAbs = static_cast<float>(std::fabs(latitudeDeg));
    const float elevation = static_cast<float>(elevationMeters);
    const float elevKm = std::max(0.0f, elevation - seaLevelMeters) / 1000.0f;

    // Temperature: equator-to-pole gradient plus elevation lapse and smooth
    // regional anomaly.
    const float temp = baseTemperatureC - latitudeLapseC *
                           (latAbs / 90.0f) *
                           (latAbs / 90.0f + 0.25f) -
                       elevationLapseCPerKm * elevKm +
                       (smoothNoiseSphere(x, y, z, 1.7) - 0.5f) * 6.0f;
    h.temperatureC = temp;

    // Precipitation: wetter equator/temperate belts, drier subtropics and
    // poles; 3D noise creates coherent rain shadows/arid patches.
    const float latitudeBand =
        0.75f + 0.45f * std::cos(static_cast<float>(lat) * 4.0f);
    const float regional = smoothNoiseSphere(x, y, z, 4.3);
    float precip = basePrecipitationMm * latitudeBand *
                   (0.55f + 0.90f * regional) *
                   (1.0f - precipitationLatitudeDrop * (1.0f - latitudeBand));
    precip *= 1.0f + orographicStrength * elevKm * 0.25f;
    h.annualPrecipitationMm = std::clamp(precip, 40.0f, 6000.0f);
    h.seasonalPrecipitationVariation =
        std::clamp(0.20f + 0.35f * (1.0f - latitudeBand) +
                       0.12f * (smoothNoiseSphere(x, y, z, 8.1) - 0.5f),
                   0.05f, 0.85f);

    const float oceanInfluence = std::clamp(
        1.0f - static_cast<float>(elevation - seaLevelMeters) / 800.0f, 0.25f,
        1.0f);
    h.soilMoisture = std::clamp(
        (h.annualPrecipitationMm / 1800.0f) * 0.72f * oceanInfluence +
            (regional - 0.5f) * 0.18f + 0.12f,
        0.02f, 0.98f);
    h.soilDepth = std::clamp(
        0.25f + 0.65f * oceanInfluence * regional +
            (h.temperatureC > 0.0f ? 0.12f : 0.02f) -
            std::max(0.0f, elevation - 1500.0f) / 3000.0f * 0.20f,
        0.05f, 1.0f);
    h.soilFertility = std::clamp(
        0.25f + 0.45f * h.soilMoisture + 0.25f * (regional - 0.3f), 0.05f, 1.0f);
    h.elevationMeters = elevation;
    h.slope = std::clamp(
        0.08f + 0.45f * smoothNoiseSphere(x, y, z, 11.3) *
                    std::clamp(elevKm * 1.5f + 0.25f, 0.25f, 1.0f),
        0.0f, 1.0f);
    h.rockCoverage = std::clamp(
        0.05f + 0.60f * std::pow(std::clamp(elevKm / 2.5f, 0.0f, 1.0f), 0.8f) *
                    (0.45f + 0.55f * (1.0f - h.soilDepth)) +
            0.15f * (smoothNoiseSphere(x, y, z, 14.9) - 0.5f),
        0.0f, 0.95f);
    h.waterProximity = std::clamp(
        (1.0f - static_cast<float>(std::fabs(elevation - seaLevelMeters)) /
                    350.0f) * 0.65f +
            h.soilMoisture * 0.35f,
        0.0f, 1.0f);
    h.solarExposure = std::clamp(
        0.35f + 0.55f * std::cos(static_cast<float>(lat)) +
            0.15f * (smoothNoiseSphere(x, y, z, 19.1) - 0.5f),
        0.05f, 1.0f);
    h.canopyCoverage = 0.0f;
    h.disturbance = std::clamp(
        0.08f + 0.25f * smoothNoiseSphere(x, y, z, 23.7) *
                    (1.0f - 0.5f * h.soilMoisture),
        0.0f, 0.85f);
    return h;
}

BotanicalHabitatSample BotanicalPlanetaryClimate::habitatAt(
    const BotanicalPlanetaryCoordinate& coordinate) const {
    return habitatAt(coordinate.latitudeDeg, coordinate.longitudeDeg,
                     coordinate.elevationMeters);
}
