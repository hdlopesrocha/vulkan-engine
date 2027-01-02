#include "src/world/weather/MoonRuntime.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/weather/AtmosphereSettings.hpp"

namespace weather {
namespace {

constexpr float kPi = 3.14159265358979323846f;

glm::vec3 safeNormalize(const glm::vec3& v, const glm::vec3& fallback) {
    const float len2 = glm::dot(v, v);
    if (!std::isfinite(len2) || len2 < 1.0e-12f) return fallback;
    return v * (1.0f / std::sqrt(len2));
}

} // namespace

MoonRuntime computeMoonRuntime(const MoonSettings& rawMoon,
                               const glm::vec3& rawSunDirTo,
                               const AtmosphereSettings& atmosphere) {
    const MoonSettings moon = weather::sanitizeMoon(rawMoon);
    MoonRuntime out;

    // orbitPhaseDeg is the live orbital phase (WeatherSystem advances it while
    // autoOrbit is enabled, and freezes it when disabled); its current value
    // always positions the Moon and sets the eccentricity distance.
    const float phase = glm::radians(moon.orbitPhaseDeg);
    const float orbitAz = phase;
    const float orbitEl =
        glm::radians(moon.orbitInclinationDeg) * std::sin(phase);
    const float az = glm::radians(moon.azimuthDeg) + orbitAz;
    const float el = glm::radians(moon.elevationDeg) + orbitEl;
    out.physicalDirection = safeNormalize(
        glm::vec3(std::cos(el) * std::sin(az), std::sin(el),
                  std::cos(el) * std::cos(az)),
        glm::vec3(0.0f, 0.0f, 1.0f));

    out.elevationDeg = glm::degrees(
        std::asin(std::clamp(out.physicalDirection.y, -1.0f, 1.0f)));

    const float minDistance = kMoonRadiusKm * 1.01f;
    const float distance = std::max(
        moon.distanceKm - moon.distanceVariationKm * std::cos(phase),
        minDistance);
    out.currentDistanceKm = distance;
    {
        // Double-precision twin of the same orbital direction/distance
        // equations, used only for the physical body state (never for the
        // legacy float sky/runtime appearance values).
        const double phaseD = glm::radians(static_cast<double>(moon.orbitPhaseDeg));
        const double orbitElD = glm::radians(static_cast<double>(moon.orbitInclinationDeg)) *
                                std::sin(phaseD);
        const double azD = glm::radians(static_cast<double>(moon.azimuthDeg)) + phaseD;
        const double elD = glm::radians(static_cast<double>(moon.elevationDeg)) + orbitElD;
        glm::dvec3 directionD(std::cos(elD) * std::sin(azD), std::sin(elD),
                              std::cos(elD) * std::cos(azD));
        const double lengthD = glm::length(directionD);
        if (lengthD > 1e-12) directionD /= lengthD;
        else directionD = glm::dvec3(0.0, 0.0, 1.0);
        const double distanceD = std::max(
            static_cast<double>(moon.distanceKm) -
                static_cast<double>(moon.distanceVariationKm) * std::cos(phaseD),
            static_cast<double>(kMoonRadiusKm) * 1.01);
        out.physicalDistanceMeters = distanceD * 1000.0;
        out.relativeEarthCentredMeters = directionD * out.physicalDistanceMeters;
    }
    out.physicalAngularRadiusRad = std::clamp(
        std::asin(std::clamp(kMoonRadiusKm / distance, 0.0f, 1.0f)),
        0.0005f, 0.1f);
    out.physicalAngularDiameterDeg =
        glm::degrees(2.0f * out.physicalAngularRadiusRad);

    // ── Atmosphere lookup (same sanitised fields SkySphere packs) ─────────
    const float scatterScale = std::max(atmosphere.scatteringScale, 0.0f);
    const glm::vec3 betaR =
        glm::max(atmosphere.rayleigh, glm::vec3(0.0f)) * scatterScale;
    const glm::vec3 betaM =
        glm::max(atmosphere.mie, glm::vec3(0.0f)) * scatterScale;
    const glm::vec3 beta = betaR + betaM;
    const float scaleHeight = std::max(atmosphere.atmosphereHeight, 1.0f);
    const float fogDensity = std::max(atmosphere.density, 0.0f);
    const float fogDistanceDensity = std::max(atmosphere.distanceDensity, 0.0f);
    out.haze01 = std::clamp(fogDensity * 1.2e4f + fogDistanceDensity * 1.5e5f,
                            0.0f, 1.0f);

    if (atmosphere.enabled) {
        const float eDeg = std::clamp(out.elevationDeg, 0.0f, 90.0f);
        const float eRad = glm::radians(eDeg);
        const float airmass = std::clamp(
            1.0f / (std::sin(eRad) + 0.50572f *
                    std::pow(eDeg + 6.07995f, -1.6364f)),
            1.0f, 40.0f);
        glm::vec3 tau = beta * (scaleHeight * airmass);
        // Existing homogeneous distance haze adds to the lunar path.
        tau += glm::vec3(fogDistanceDensity * scaleHeight * airmass);
        out.atmosphericTransmittance =
            glm::exp(-glm::clamp(tau, glm::vec3(0.0f), glm::vec3(40.0f)));
    } else {
        out.atmosphericTransmittance = glm::vec3(1.0f);
    }
    out.atmosphericTransmittanceLuma = glm::dot(
        out.atmosphericTransmittance, glm::vec3(0.2126f, 0.7152f, 0.0722f));

    // ── Atmospheric refraction lift and vertical compression ─────────────
    float refractionLift = 0.0f;
    float compressionFactor = 1.0f;
    if (moon.atmosphericRefraction && atmosphere.enabled) {
        const float elPos = std::max(out.elevationDeg, 0.0f);
        float arcmin = 1.02f / std::tan(glm::radians(
            elPos + 10.3f / (elPos + 5.11f)));
        arcmin = std::clamp(arcmin, 0.0f, 35.0f);
        const float betaLuma = glm::dot(beta, glm::vec3(0.2126f, 0.7152f, 0.0722f));
        const float scatterDensity =
            std::clamp(betaLuma * scaleHeight / 0.14f, 0.25f, 1.5f);
        const float density =
            scatterDensity * (0.65f + 0.35f * out.haze01);
        const float horizonFade =
            glm::smoothstep(-2.0f, 0.0f, out.elevationDeg);
        refractionLift = glm::radians(
            std::min(arcmin * density, 36.0f) / 60.0f) * horizonFade;
        out.refractionOffsetRad = refractionLift;

        const float horizonWeight =
            1.0f - glm::smoothstep(0.0f, 25.0f, std::max(out.elevationDeg, 0.0f));
        const float atmoWeight =
            std::clamp(scatterDensity * (0.75f + 0.25f * out.haze01), 0.0f, 1.0f);
        const float strength =
            std::clamp(moon.atmosphericCompression, 0.0f, 1.0f);
        compressionFactor = 1.0f -
            0.25f * strength * horizonWeight * atmoWeight;
        if (compressionFactor < 0.25f) compressionFactor = 0.25f;
    }
    out.verticalCompression = compressionFactor;

    const glm::vec3& m = out.physicalDirection;
    const float horizontal = std::sqrt(std::max(1.0f - m.y * m.y, 0.0f));
    if (refractionLift > 1.0e-8f && horizontal > 1.0e-5f) {
        const float elev = std::asin(std::clamp(m.y, -1.0f, 1.0f));
        const float appElev = std::min(elev + refractionLift, kPi * 0.5f);
        const glm::vec2 xz = glm::vec2(m.x, m.z) / horizontal;
        out.apparentDirection = safeNormalize(
            glm::vec3(xz.x * std::cos(appElev), std::sin(appElev),
                      xz.y * std::cos(appElev)),
            m);
    } else {
        // Keep the horizontal direction and rotate the elevation only.
        out.apparentDirection = m;
    }
    out.apparentElevationDeg = glm::degrees(std::asin(
        std::clamp(out.apparentDirection.y, -1.0f, 1.0f)));

    // ── Artistic Moon Illusion curve (independent of atmosphere/physics) ──
    float magnification = 1.0f;
    const float maxMag = std::clamp(moon.illusionMaxMagnification, 1.0f, 1.6f);
    if (moon.illusionEnabled && maxMag > 1.0001f) {
        const float span = glm::mix(
            12.0f, 70.0f, std::clamp(moon.illusionHorizonInfluence, 0.0f, 1.0f));
        const float t = std::clamp(std::max(out.elevationDeg, 0.0f) /
                                   std::max(span, 1.0e-3f), 0.0f, 1.0f);
        const float smooth = t * t * (3.0f - 2.0f * t);
        const float horizon = std::clamp(1.0f - smooth, 0.0f, 1.0f);
        const float curve = std::clamp(moon.illusionCurve, 0.25f, 8.0f);
        magnification = 1.0f + (maxMag - 1.0f) *
            std::pow(horizon, curve);
    }
    out.apparentMagnification = magnification;
    out.apparentAngularDiameterDeg =
        out.physicalAngularDiameterDeg * magnification;

    // ── Phase and radiometric Moonlight ───────────────────────────────────
    const glm::vec3 sunDirTo = safeNormalize(rawSunDirTo, glm::vec3(0.0f, -1.0f, 0.0f));
    const float cosAlpha = std::clamp(-glm::dot(m, sunDirTo), -1.0f, 1.0f);
    out.phaseAngleRad = std::acos(cosAlpha);
    out.illuminatedFraction = std::clamp((1.0f + cosAlpha) * 0.5f, 0.0f, 1.0f);
    const float lambert =
        (std::sin(out.phaseAngleRad) +
         (kPi - out.phaseAngleRad) * cosAlpha) / kPi;
    out.phaseFactor = std::clamp(
        moon.moonlightPhaseIntensity ? lambert : out.illuminatedFraction,
        0.0f, 1.0f);
    const glm::vec3 waxingVec = glm::cross(m, sunDirTo);
    out.waxingSign = waxingVec.y;

    const float horizonGate = glm::smoothstep(-0.02f, 0.05f, m.y);
    const float distanceRatio = kMoonMeanDistanceKm / distance;
    const float distanceFactor = distanceRatio * distanceRatio;
    const float brightness = std::clamp(moon.brightness, 0.0f, 10.0f);
    const float userIntensity = std::clamp(moon.moonlightIntensity, 0.0f, 4.0f);
    const float scalar = kMoonlightCalibration * brightness * userIntensity *
                         out.phaseFactor * distanceFactor * horizonGate;
    const glm::vec3 trans = moon.moonlightAtmosphericAttenuation
        ? out.atmosphericTransmittance : glm::vec3(1.0f);
    const glm::vec3 color =
        glm::max(moon.moonlightColor, glm::vec3(0.0f)) * trans * scalar;
    out.moonlightColor = color;
    out.moonlightIntensity = glm::dot(color, glm::vec3(0.2126f, 0.7152f, 0.0722f));
    out.moonlightEnabled = moon.enabled && moon.moonlightEnabled &&
                           out.moonlightIntensity > 1.0e-7f;
    if (!out.moonlightEnabled) out.moonlightColor = glm::vec3(0.0f);
    // Optional Moon shadows are active at night/twilight only. While the Sun
    // is above the horizon its shadows dominate and adding a second SDF shadow
    // march per pixel would be an unnecessary cost; Moonlight itself remains
    // active for simultaneous Sun+Moon illumination.
    out.castShadows = out.moonlightEnabled && moon.moonlightShadows &&
                      sunDirTo.y <= 0.05f;
    out.shadowSoftness = std::clamp(moon.moonlightShadowSoftness, 0.0f, 64.0f);
    out.lightDirection = -m;
    out.haloEnabled = moon.haloEnabled && moon.enabled;
    out.haloIntensity = moon.haloIntensity;
    out.haloRadiusRad = glm::radians(std::clamp(moon.haloRadiusDeg, 0.5f, 15.0f));
    return out;
}

const char* moonPhaseName(const MoonRuntime& runtime) {
    const float f = std::clamp(runtime.illuminatedFraction, 0.0f, 1.0f);
    const bool waxing = runtime.waxingSign >= 0.0f;
    if (f < 0.02f) return "New Moon";
    if (f > 0.98f) return "Full Moon";
    if (f < 0.46f) return waxing ? "Waxing Crescent" : "Waning Crescent";
    if (f <= 0.54f) return waxing ? "First Quarter" : "Last Quarter";
    return waxing ? "Waxing Gibbous" : "Waning Gibbous";
}

} // namespace weather
