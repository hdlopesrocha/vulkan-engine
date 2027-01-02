#include "src/world/planetary/EarthAtmosphereModel.hpp"

#include <algorithm>
#include <cmath>

namespace {

glm::dvec3 maxVec3(const glm::vec3& v, double lo) {
    return glm::dvec3(std::max(static_cast<double>(v.x), lo),
                      std::max(static_cast<double>(v.y), lo),
                      std::max(static_cast<double>(v.z), lo));
}

glm::dvec3 expNeg(const glm::dvec3& v) {
    return glm::dvec3(std::exp(-std::clamp(v.x, 0.0, 80.0)),
                      std::exp(-std::clamp(v.y, 0.0, 80.0)),
                      std::exp(-std::clamp(v.z, 0.0, 80.0)));
}

} // namespace

EarthAtmosphereModel::Medium EarthAtmosphereModel::buildMedium(
    const AtmosphereSettings& settings, float densityScale,
    float visibilityKmOverride, float hazeScale,
    double planetRadiusMeters) {
    Medium m;
    const double scatteringScale =
        std::clamp(static_cast<double>(settings.scatteringScale), 0.0, 8.0);
    const double density =
        std::clamp(std::isfinite(densityScale) ? static_cast<double>(densityScale) : 1.0,
                   0.0, 8.0);
    const double aerosol = std::clamp(
        static_cast<double>(settings.aerosolDensity), 0.0, 4.0);
    const double absorption = std::clamp(
        static_cast<double>(settings.absorption), 0.0, 8.0);
    m.planetRadiusMeters = std::clamp(planetRadiusMeters, 100000.0, 3.0e7);
    m.topAltitudeMeters = std::clamp(
        static_cast<double>(settings.atmosphereThicknessKm) * 1000.0,
        5000.0, m.planetRadiusMeters * 0.5);
    m.scaleHeightRayleigh =
        std::clamp(static_cast<double>(settings.atmosphereHeight), 500.0, 100000.0);
    m.scaleHeightMie = std::max(1200.0, m.scaleHeightRayleigh * 0.15);
    m.ozoneCenterMeters = 25000.0;
    m.ozoneHalfWidthMeters = 15000.0;
    m.betaRayleigh = maxVec3(settings.rayleigh, 0.0) *
                     (scatteringScale * density);
    m.betaMie = maxVec3(settings.mie, 0.0) *
                (scatteringScale * aerosol * density);
    m.betaOzone = glm::dvec3(0.65, 1.0, 0.30) * (1.4e-6 * absorption * density);
    const double visibilityKm = std::clamp(
        visibilityKmOverride > 0.0f ? static_cast<double>(visibilityKmOverride)
                                    : static_cast<double>(settings.visibilityKm),
        0.5, 300.0);
    m.visibilityKm = visibilityKm;
    const double hazeExtinction =
        0.09 * 3.912 / (visibilityKm * 1000.0);
    const double hazeMul =
        std::clamp(std::isfinite(hazeScale) ? static_cast<double>(hazeScale) : 1.0,
                   0.0, 16.0);
    m.betaHaze = glm::dvec3(hazeExtinction * density * hazeMul);
    m.mieAnisotropy = std::clamp(
        static_cast<double>(settings.mieAnisotropy), -0.95, 0.95);
    m.multipleScattering =
        std::max(static_cast<double>(settings.multiScattering), 0.0);
    m.skyExposure = std::max(static_cast<double>(settings.skyExposure), 0.0);
    m.atmosphereDensityScale = density;
    m.cloudAtmosphereAttenuation = std::clamp(
        static_cast<double>(settings.cloudAtmosphereAttenuation), 0.0, 1.0);
    return m;
}

bool EarthAtmosphereModel::intersectSphere(const glm::dvec3& origin,
                                           const glm::dvec3& direction,
                                           double radius, double& tNear,
                                           double& tFar) {
    const double b = glm::dot(origin, direction);
    const double c = glm::dot(origin, origin) - radius * radius;
    const double disc = b * b - c;
    if (disc < 0.0) {
        tNear = 0.0;
        tFar = 0.0;
        return false;
    }
    const double s = std::sqrt(std::max(disc, 0.0));
    tNear = -b - s;
    tFar = -b + s;
    return tFar > 0.0;
}

EarthAtmosphereModel::RaySegment EarthAtmosphereModel::raySegment(
    const glm::dvec3& origin, const glm::dvec3& direction,
    const Medium& medium) {
    RaySegment seg;
    const double R = medium.planetRadiusMeters;
    const double top = R + medium.topAltitudeMeters;
    const double r0 = glm::length(origin);
    if (r0 < R - 1.0) return seg;

    double g0 = 0.0, g1 = 0.0;
    if (r0 <= R + 1.0) {
        // On/just above the reference surface: only a ray with a downward
        // radial component enters the ground at t = 0; horizontal/upward rays
        // remain in the atmosphere (horizon/zenith views from the surface).
        const double radial = glm::length(direction) > 1.0e-9
            ? glm::dot(glm::normalize(origin), glm::normalize(direction))
            : 0.0;
        if (radial < -1.0e-7) {
            seg.hitsGround = true;
            seg.groundT = 0.0;
        }
    } else if (intersectSphere(origin, direction, R, g0, g1)) {
        double t = g0 >= 1.0e-4 ? g0 : g1;
        if (t >= 1.0e-4) {
            seg.hitsGround = true;
            seg.groundT = t;
        }
    }

    double a0 = 0.0, a1 = 0.0;
    if (r0 < top) {
        if (intersectSphere(origin, direction, top, a0, a1)) {
            seg.hitsAtmosphere = true;
            seg.enterT = 0.0;
            seg.exitT = std::max(a1, 0.0);
        }
    } else if (intersectSphere(origin, direction, top, a0, a1) && a1 > 0.0) {
        seg.hitsAtmosphere = true;
        seg.enterT = std::max(a0, 0.0);
        seg.exitT = a1;
    }
    if (seg.hitsAtmosphere && seg.hitsGround && seg.groundT < seg.exitT) {
        seg.exitT = std::max(seg.groundT, seg.enterT);
        if (seg.exitT <= seg.enterT + 1.0e-4 && seg.groundT <= 1.0e-4)
            seg.hitsAtmosphere = false;
    }
    if (seg.hitsAtmosphere) {
        seg.pathLength = std::max(seg.exitT - seg.enterT, 0.0);
    }
    return seg;
}

double EarthAtmosphereModel::rayleighDensity(double altitudeMeters,
                                             const Medium& medium) {
    const double h = std::max(altitudeMeters, 0.0);
    return std::exp(-std::clamp(h / medium.scaleHeightRayleigh, 0.0, 60.0));
}

double EarthAtmosphereModel::mieDensity(double altitudeMeters,
                                        const Medium& medium) {
    const double h = std::max(altitudeMeters, 0.0);
    return std::exp(-std::clamp(h / medium.scaleHeightMie, 0.0, 60.0));
}

double EarthAtmosphereModel::ozoneDensity(double altitudeMeters,
                                          const Medium& medium) {
    const double z = (altitudeMeters - medium.ozoneCenterMeters) /
                     std::max(medium.ozoneHalfWidthMeters, 1.0);
    return std::exp(-std::clamp(z * z, 0.0, 60.0));
}

glm::dvec3 EarthAtmosphereModel::extinctionAtAltitude(
    double altitudeMeters, const Medium& medium) {
    const double rhoR = rayleighDensity(altitudeMeters, medium);
    const double rhoM = mieDensity(altitudeMeters, medium);
    const double rhoO = ozoneDensity(altitudeMeters, medium);
    return medium.betaRayleigh * rhoR +
           (medium.betaMie + medium.betaHaze) * rhoM +
           medium.betaOzone * rhoO;
}

double EarthAtmosphereModel::rayleighPhase(double cosTheta) {
    const double pi = 3.14159265358979323846;
    const double mu = std::clamp(cosTheta, -1.0, 1.0);
    return (3.0 / (16.0 * pi)) * (1.0 + mu * mu);
}

double EarthAtmosphereModel::miePhase(double cosTheta, double g) {
    const double pi = 3.14159265358979323846;
    const double gg = std::clamp(g, -0.95, 0.95);
    const double g2 = gg * gg;
    const double mu = std::clamp(cosTheta, -1.0, 1.0);
    const double denom =
        std::pow(std::max(1.0 + g2 - 2.0 * gg * mu, 1.0e-4), 1.5);
    return (1.0 - g2) / std::max(denom, 1.0e-4) / (4.0 * pi);
}

glm::dvec3 EarthAtmosphereModel::opticalDepthSegment(
    const glm::dvec3& origin, const glm::dvec3& direction, double tStart,
    double tEnd, const Medium& medium, int steps) {
    if (!(tEnd > tStart) || steps <= 0) return glm::dvec3(0.0);
    const int count = std::clamp(steps, 1, 256);
    const double dt = (tEnd - tStart) / static_cast<double>(count);
    const double R = medium.planetRadiusMeters;
    glm::dvec3 tau(0.0);
    for (int i = 0; i < count; ++i) {
        const double t = tStart + (static_cast<double>(i) + 0.5) * dt;
        const glm::dvec3 p = origin + direction * t;
        const double alt = std::max(glm::length(p) - R, 0.0);
        tau += extinctionAtAltitude(alt, medium) * dt;
    }
    return tau;
}

glm::dvec3 EarthAtmosphereModel::opticalDepth(const glm::dvec3& origin,
                                              const glm::dvec3& direction,
                                              const Medium& medium, int steps,
                                              double maxDistance) {
    const RaySegment seg = raySegment(origin, direction, medium);
    if (!seg.hitsAtmosphere) return glm::dvec3(0.0);
    const double tEnd = maxDistance > 0.0
        ? std::min(seg.exitT, seg.enterT + maxDistance)
        : seg.exitT;
    return opticalDepthSegment(origin, direction, seg.enterT, tEnd, medium,
                               steps);
}

glm::dvec3 EarthAtmosphereModel::transmittance(const glm::dvec3& origin,
                                               const glm::dvec3& direction,
                                               const Medium& medium,
                                               int steps, double maxDistance) {
    return expNeg(opticalDepth(origin, direction, medium, steps, maxDistance));
}

glm::dvec3 EarthAtmosphereModel::sunTransmittance(
    const glm::dvec3& point, const glm::dvec3& sunDirection,
    const Medium& medium, int steps) {
    const glm::dvec3 s = glm::length(sunDirection) > 1.0e-9
        ? glm::normalize(sunDirection)
        : glm::dvec3(0.0, 1.0, 0.0);
    const double r0 = glm::length(point);
    const double R = medium.planetRadiusMeters;
    const double top = R + medium.topAltitudeMeters;
    if (r0 < R - 1.0) return glm::dvec3(0.0);
    // A ray toward the sun that crosses the solid planet is blocked.
    double g0 = 0.0, g1 = 0.0;
    if (r0 < R + 1.0) {
        // Point on the surface: sun below local horizon is blocked.
        if (glm::dot(glm::normalize(point), s) <= 0.0)
            return glm::dvec3(0.0);
    } else if (intersectSphere(point, s, R, g0, g1)) {
        if (g0 > 0.0 || g1 > 0.0) return glm::dvec3(0.0);
    }
    if (r0 >= top) return glm::dvec3(1.0);
    double a0 = 0.0, a1 = 0.0;
    if (!intersectSphere(point, s, top, a0, a1)) return glm::dvec3(1.0);
    const double tEnd = std::max(a1, 0.0);
    if (tEnd <= 1.0e-6) return glm::dvec3(1.0);
    return expNeg(opticalDepthSegment(point, s, 0.0, tEnd, medium, steps));
}

glm::dvec3 EarthAtmosphereModel::scatter(
    const glm::dvec3& origin, const glm::dvec3& direction,
    const glm::dvec3& sunDirection, const glm::vec3& sunColor,
    double sunIntensity, const Medium& medium, int steps, int sunSteps,
    double maxDistance) {
    glm::dvec3 dir = glm::length(direction) > 1.0e-9
        ? glm::normalize(direction)
        : glm::dvec3(0.0, 0.0, 1.0);
    const glm::dvec3 sunDir = glm::length(sunDirection) > 1.0e-9
        ? glm::normalize(sunDirection)
        : glm::dvec3(0.0, 1.0, 0.0);
    const RaySegment seg = raySegment(origin, dir, medium);
    if (!seg.hitsAtmosphere) return glm::dvec3(0.0);
    const double tStart = seg.enterT;
    double tEnd = seg.exitT;
    if (maxDistance > 0.0) tEnd = std::min(tEnd, tStart + maxDistance);
    if (!(tEnd > tStart + 1.0e-6)) return glm::dvec3(0.0);

    const int viewCount = std::clamp(steps, 1, 128);
    const int sunCount = std::clamp(sunSteps, 1, 64);
    const double R = medium.planetRadiusMeters;
    const double ds = (tEnd - tStart) / static_cast<double>(viewCount);
    const double mu = glm::dot(dir, sunDir);
    const double phaseR = rayleighPhase(mu);
    const double phaseM = miePhase(mu, medium.mieAnisotropy);

    glm::dvec3 radiance(0.0);
    glm::dvec3 Tview(1.0);
    glm::dvec3 tauView(0.0);
    double refAltitude = 0.0;
    glm::dvec3 refPoint(0.0);
    bool haveRef = false;
    for (int i = 0; i < viewCount; ++i) {
        const double s0 = tStart + static_cast<double>(i) * ds;
        const double tm = s0 + 0.5 * ds;
        const glm::dvec3 p = origin + dir * tm;
        const double alt = std::max(glm::length(p) - R, 0.0);
        if (!haveRef) {
            refPoint = p;
            refAltitude = alt;
            haveRef = true;
        }
        const double rhoR = rayleighDensity(alt, medium);
        const double rhoM = mieDensity(alt, medium);
        const double rhoO = ozoneDensity(alt, medium);
        const glm::dvec3 sigma =
            medium.betaRayleigh * rhoR +
            (medium.betaMie + medium.betaHaze) * rhoM +
            medium.betaOzone * rhoO;
        const glm::dvec3 Tstep = expNeg(sigma * ds);
        const glm::dvec3 Tmid = Tview * expNeg(sigma * (0.5 * ds));
        const glm::dvec3 Tsun =
            sunTransmittance(p, sunDir, medium, sunCount);
        const glm::dvec3 scatterCoeff =
            medium.betaRayleigh * (rhoR * phaseR) +
            (medium.betaMie + medium.betaHaze) * (rhoM * phaseM);
        radiance += Tmid * scatterCoeff * Tsun * ds;
        Tview *= Tstep;
        tauView += sigma * ds;
    }

    // Practical bounded multiple-scattering lift (two-stream style, matching
    // the existing AtmosphereLut approximation): isotropic diffuse term tied to
    // the sun transmittance at the first in-atmosphere sample and the view
    // optical depth. Zero for zero sun/multiple scattering.
    if (medium.multipleScattering > 0.0 && haveRef) {
        (void)refAltitude;
        const glm::dvec3 Tsun =
            sunTransmittance(refPoint, sunDir, medium, sunCount);
        const double sunUp =
            std::max(glm::dot(glm::normalize(refPoint), sunDir), 0.0);
        const double skyOpen =
            1.0 - std::exp(-std::max(tauView.y, 0.0));
        const glm::dvec3 ambient =
            glm::dvec3(0.35, 0.48, 0.65) *
            (medium.multipleScattering * 0.18 * (0.25 + 0.75 * sunUp) *
             skyOpen);
        radiance += Tsun * ambient;
    }

    const glm::dvec3 sunColorD(sunColor);
    const double intensity = std::max(sunIntensity, 0.0);
    // Same Earth display exposure as the GLSL Earth atmosphere.
    return radiance * sunColorD * intensity * medium.skyExposure * 2.2;
}
