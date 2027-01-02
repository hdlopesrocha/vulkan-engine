#include "src/world/planetary/EarthCloudModel.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include <stb/stb_perlin.h>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = 180.0 / kPi;

double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }

double smoothstep(double e0, double e1, double x) {
    if (e1 <= e0) return x >= e1 ? 1.0 : 0.0;
    const double t = clamp01((x - e0) / (e1 - e0));
    return t * t * (3.0 - 2.0 * t);
}

double wrapPi(double angle) {
    while (angle > kPi) angle -= 2.0 * kPi;
    while (angle < -kPi) angle += 2.0 * kPi;
    return angle;
}

glm::dvec3 quatRotate(const glm::dquat& q, const glm::dvec3& v) {
    const glm::dvec3 u(q.x, q.y, q.z);
    return v + 2.0 * glm::cross(u, glm::cross(u, v) + q.w * v);
}

glm::dquat conjugateQuat(const glm::dquat& q) {
    return glm::dquat(q.w, -q.x, -q.y, -q.z);
}

} // namespace

glm::dvec3 EarthCloudModel::directionFromLatLon(double latitudeDeg,
                                                double longitudeDeg) {
    const double lat = latitudeDeg / kDeg;
    const double lon = longitudeDeg / kDeg;
    const double cosLat = std::cos(lat);
    return glm::normalize(glm::dvec3(cosLat * std::cos(lon), std::sin(lat),
                                     cosLat * std::sin(lon)));
}

glm::dvec2 EarthCloudModel::latLonFromDirection(const glm::dvec3& direction) {
    const glm::dvec3 d = glm::length(direction) > 1.0e-9
        ? glm::normalize(direction)
        : glm::dvec3(0.0, 1.0, 0.0);
    const double lat = std::asin(std::clamp(d.y, -1.0, 1.0)) * kDeg;
    const double lon = std::atan2(d.z, d.x) * kDeg;
    return glm::dvec2(lat, lon);
}

glm::dvec3 EarthCloudModel::rotateAroundY(const glm::dvec3& direction,
                                          double angleRad) {
    const double c = std::cos(angleRad);
    const double s = std::sin(angleRad);
    return glm::dvec3(c * direction.x + s * direction.z, direction.y,
                      -s * direction.x + c * direction.z);
}

glm::dvec3 EarthCloudModel::planetFixedFromInertialDirection(
    const glm::dvec3& inertialDirection,
    const glm::dquat& planetFixedToAstronomical) {
    const glm::dquat q = glm::length(glm::dvec4(
        planetFixedToAstronomical.x, planetFixedToAstronomical.y,
        planetFixedToAstronomical.z, planetFixedToAstronomical.w)) > 1.0e-9
        ? glm::normalize(planetFixedToAstronomical)
        : glm::dquat(1.0, 0.0, 0.0, 0.0);
    const glm::dvec3 d = glm::length(inertialDirection) > 1.0e-9
        ? glm::normalize(inertialDirection)
        : glm::dvec3(0.0, 0.0, 1.0);
    const glm::dvec3 fixed = quatRotate(conjugateQuat(q), d);
    return glm::normalize(fixed);
}

double EarthCloudModel::valueNoise(const glm::dvec3& p) {
    const double n = static_cast<double>(
        stb_perlin_noise3(static_cast<float>(p.x), static_cast<float>(p.y),
                          static_cast<float>(p.z), 0, 0, 0));
    return clamp01(0.5 + 0.5 * n);
}

double EarthCloudModel::fbm(const glm::dvec3& p, int octaves) {
    const int count = std::clamp(octaves, 1, 8);
    double sum = 0.0;
    double amplitude = 0.5;
    double total = 0.0;
    glm::dvec3 q = p;
    for (int i = 0; i < count; ++i) {
        sum += valueNoise(q) * amplitude;
        total += amplitude;
        amplitude *= 0.5;
        q = q * 2.03 + glm::dvec3(17.1, -9.7, 5.3);
    }
    return total > 0.0 ? sum / total : 0.0;
}

double EarthCloudModel::weatherMod(const glm::dvec3& planetFixedDirection,
                                   const EarthAtmosphereFrame& frame) {
    const glm::dvec3 d = glm::length(planetFixedDirection) > 1.0e-9
        ? glm::normalize(planetFixedDirection)
        : glm::dvec3(0.0, 1.0, 0.0);
    double mod = 1.0;
    const CloudDynamicsSettings& dyn = frame.dynamics;
    if (dyn.enabled) {
        const double humidity = std::clamp(static_cast<double>(dyn.humidity), 0.0, 1.0);
        const double development =
            std::clamp(static_cast<double>(dyn.cloudDevelopment), 0.0, 1.0);
        const double storm =
            std::clamp(static_cast<double>(dyn.stormIntensity), 0.0, 1.0);
        mod *= 0.78 + 0.34 * humidity + 0.30 * development + 0.25 * storm;
        const double Rkm = frame.planetRadiusMeters * 0.001;
        const double lon = std::atan2(d.z, d.x);
        const double lat = std::asin(std::clamp(d.y, -1.0, 1.0));
        const double cosLat = std::max(std::cos(lat), 0.05);
        if (dyn.stormRadiusKm > 1.0 && storm > 0.0) {
            const double stormLon = static_cast<double>(dyn.stormCenterXKm) / Rkm;
            const double stormLat = static_cast<double>(dyn.stormCenterZKm) / Rkm;
            const double dl = wrapPi(lon - stormLon) * cosLat * Rkm;
            const double dt = (lat - stormLat) * Rkm;
            const double dist = std::sqrt(dl * dl + dt * dt);
            const double cell = std::exp(-(dist * dist) /
                std::max(static_cast<double>(dyn.stormRadiusKm) *
                         static_cast<double>(dyn.stormRadiusKm), 1.0));
            mod *= 1.0 + 0.55 * storm * cell;
        }
        const double frontStrength =
            std::clamp(static_cast<double>(dyn.frontStrength), 0.0, 1.0);
        if (frontStrength > 0.0 && dyn.frontWidthKm > 1.0) {
            const double dirLen = std::sqrt(
                static_cast<double>(dyn.frontDirX) * dyn.frontDirX +
                static_cast<double>(dyn.frontDirZ) * dyn.frontDirZ);
            if (dirLen > 1.0e-4) {
                const double fx = dyn.frontDirX / dirLen;
                const double fz = dyn.frontDirZ / dirLen;
                const double chartX = lon * cosLat * Rkm;
                const double chartZ = lat * Rkm;
                const double along = chartX * fx + chartZ * fz -
                    static_cast<double>(dyn.frontPositionKm);
                const double band = std::exp(-(along * along) /
                    std::max(static_cast<double>(dyn.frontWidthKm) *
                             static_cast<double>(dyn.frontWidthKm), 1.0));
                mod *= 1.0 + 0.35 * frontStrength * band;
            }
        }
    }
    mod *= 1.0 + 0.25 * static_cast<double>(frame.weatherProfile.storminess);
    return mod;
}

double EarthCloudModel::verticalProfile(const EarthCloudLayerParameters& layer,
                                        double height01) {
    if (height01 < 0.0 || height01 > 1.0) return 0.0;
    const double base = smoothstep(0.0, 0.10 + 0.04 * layer.verticalDevelopment,
                                   height01);
    const double topStart = std::max(
        0.35, 0.62 - 0.15 * layer.verticalDevelopment);
    const double top = 1.0 - smoothstep(topStart, 1.0, height01);
    const double shape = std::pow(std::max(1.0 - height01, 0.0),
                                  0.55 - 0.20 * layer.verticalDevelopment);
    return clamp01(base * top * (0.65 + 0.35 * shape));
}

double EarthCloudModel::layerDensityAt(const glm::dvec3& pointPlanetFixed,
                                       int layerIndex,
                                       const EarthAtmosphereFrame& frame) {
    if (!frame.cloudsEnabled || layerIndex < 0 || layerIndex >= 3) return 0.0;
    const EarthCloudLayerParameters& layer =
        frame.layers[static_cast<std::size_t>(layerIndex)];
    if (!layer.enabled || layer.coverage <= 0.0 || layer.density <= 0.0 ||
        layer.thicknessMeters <= 1.0)
        return 0.0;
    const double r = glm::length(pointPlanetFixed);
    if (!(r > 1.0)) return 0.0;
    const double R = frame.planetRadiusMeters;
    const double altitude = r - R;
    const double h01 =
        (altitude - layer.baseAltitudeMeters) / layer.thicknessMeters;
    if (h01 < 0.0 || h01 > 1.0) return 0.0;
    const double vertical = verticalProfile(layer, h01);
    if (vertical <= 0.0) return 0.0;

    const glm::dvec3 dir = pointPlanetFixed / r;
    const double effectiveTime = static_cast<double>(frame.cloudTimeSeconds) *
        static_cast<double>(frame.cloudTimeScale);
    const double windAngle = effectiveTime *
        (1.2e-4 * std::max(static_cast<double>(frame.cloudWindResponse), 0.0) *
         static_cast<double>(layer.windMultiplier));
    const glm::dvec3 advected = rotateAroundY(dir, windAngle);
    const double baseFrequency = std::max(
        R * static_cast<double>(layer.scale) * 0.007, 0.5);
    const glm::dvec3 seedOffset(
        11.7 * static_cast<double>(layerIndex + 1),
        -7.3 * static_cast<double>(layerIndex + 1),
        4.9 * static_cast<double>(layerIndex + 1));
    glm::dvec3 q = advected * baseFrequency + seedOffset;
    q.y += h01 * (1.2 + 1.4 * static_cast<double>(layer.verticalDevelopment));
    const double detail = fbm(q, frame.cloudOctavesFar);
    const double fine = fbm(q * 4.0 + glm::dvec3(3.1, 8.2, -5.7),
                            std::max(frame.cloudOctavesNear - 1, 1));
    const double combined = detail * 0.72 + fine * 0.28;

    const double localMod = weatherMod(dir, frame);
    const double coverage = clamp01(
        static_cast<double>(layer.coverage) * localMod);
    if (coverage <= 1.0e-4) return 0.0;
    const double threshold = 0.68 - 0.46 * coverage;
    const double mass = smoothstep(threshold - 0.012,
                                   std::min(threshold + 0.075, 1.12), combined);
    if (mass <= 0.0) return 0.0;
    const double core = 0.55 + 0.45 * static_cast<double>(layer.internalVariation) *
        smoothstep(0.15, 0.85, combined);
    const double erosion = 1.0 - 0.35 * static_cast<double>(layer.edgeErosion) *
        (1.0 - smoothstep(0.0, 0.35, mass));
    const double densityNormalized =
        clamp01(mass * vertical * core * erosion);
    return densityNormalized *
           static_cast<double>(layer.extinctionPerMeter) *
           static_cast<double>(layer.density);
}

double EarthCloudModel::densityAt(const glm::dvec3& pointPlanetFixed,
                                  const EarthAtmosphereFrame& frame,
                                  int* dominantLayer) {
    double best = 0.0;
    int bestLayer = -1;
    for (int i = 0; i < 3; ++i) {
        const double d = layerDensityAt(pointPlanetFixed, i, frame);
        if (d > best) {
            best = d;
            bestLayer = i;
        }
    }
    if (dominantLayer) *dominantLayer = bestLayer;
    return best;
}

double EarthCloudModel::densityAtInertialPoint(
    const glm::dvec3& pointPlanetFixedOrigin,
    const glm::dquat& planetFixedToAstronomical,
    const EarthAtmosphereFrame& frame, int* dominantLayer) {
    const glm::dvec3 dir = glm::length(pointPlanetFixedOrigin) > 1.0e-9
        ? glm::normalize(pointPlanetFixedOrigin)
        : glm::dvec3(0.0, 0.0, 1.0);
    const double radius = glm::length(pointPlanetFixedOrigin);
    const glm::dvec3 fixedDir = planetFixedFromInertialDirection(
        dir, planetFixedToAstronomical);
    return densityAt(fixedDir * radius, frame, dominantLayer);
}

double EarthCloudModel::opticalDepthAlongRay(const glm::dvec3& originPlanetFixed,
                                             const glm::dvec3& direction,
                                             const EarthAtmosphereFrame& frame,
                                             int steps) {
    const glm::dvec3 d = glm::length(direction) > 1.0e-9
        ? glm::normalize(direction)
        : glm::dvec3(0.0, 0.0, 1.0);
    const double R = frame.planetRadiusMeters;
    const double r0 = glm::length(originPlanetFixed);
    const double top = R + static_cast<double>(frame.atmosphereTopAltitudeMeters);
    const double b = glm::dot(originPlanetFixed, d);
    const double cTop = r0 * r0 - top * top;
    const double disc = b * b - cTop;
    if (disc < 0.0) return 0.0;
    const double sd = std::sqrt(std::max(disc, 0.0));
    double t0 = std::max(-b - sd, 0.0);
    double t1 = -b + sd;
    // Clip at the ground.
    const double cGround = r0 * r0 - R * R;
    const double dg = b * b - cGround;
    if (dg >= 0.0) {
        const double sg = std::sqrt(std::max(dg, 0.0));
        const double tg0 = -b - sg;
        const double tg1 = -b + sg;
        const double groundT = tg0 >= 0.0 ? tg0 : tg1;
        if (groundT >= 0.0 && groundT < t1) t1 = groundT;
    }
    if (!(t1 > t0 + 1.0e-6)) return 0.0;
    const int count = std::clamp(steps, 4, 128);
    const double dt = (t1 - t0) / static_cast<double>(count);
    double tau = 0.0;
    for (int i = 0; i < count; ++i) {
        const double t = t0 + (static_cast<double>(i) + 0.5) * dt;
        const glm::dvec3 p = originPlanetFixed + d * t;
        tau += densityAt(p, frame) * dt;
    }
    return std::max(tau, 0.0);
}

double EarthCloudModel::transmittanceAlongRay(const glm::dvec3& originPlanetFixed,
                                              const glm::dvec3& direction,
                                              const EarthAtmosphereFrame& frame,
                                              int steps) {
    return std::exp(-std::clamp(
        opticalDepthAlongRay(originPlanetFixed, direction, frame, steps),
        0.0, 80.0));
}

double EarthCloudModel::sunTransmittanceAt(const glm::dvec3& pointPlanetFixed,
                                           const glm::dvec3& sunDirectionPlanetFixed,
                                           const EarthAtmosphereFrame& frame,
                                           int steps) {
    const glm::dvec3 d = glm::length(sunDirectionPlanetFixed) > 1.0e-9
        ? glm::normalize(sunDirectionPlanetFixed)
        : glm::dvec3(0.0, 1.0, 0.0);
    const int count = std::clamp(steps, 1, 16);
    const double maxDistance = 60000.0;
    const double step = maxDistance / static_cast<double>(count);
    double tau = 0.0;
    for (int i = 0; i < count; ++i) {
        const glm::dvec3 p = pointPlanetFixed +
            d * ((static_cast<double>(i) + 0.5) * step);
        tau += densityAt(p, frame) * step;
    }
    return std::exp(-std::clamp(tau, 0.0, 80.0));
}
