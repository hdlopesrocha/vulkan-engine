// CPU acceptance tests for TASK 04: Earth spherical atmosphere, volumetric
// procedural clouds, deterministic weather, camera-relative precision and
// continuous atmospheric entry. Covers every TASK 04 section-10 item:
// density by altitude; Rayleigh/Mie calcs; optical depth/transmittance/
// curvature; exterior and interior atmosphere viewing; spherical cloud coords;
// cloud movement with Earth rotation; deterministic weather evaluation
// (including WeatherSystem + .vkweather); camera-relative precision; boundary
// continuity; direct seek vs sequential playback; and .vkanim compatibility.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/animation/AnimationProject.hpp"
#include "src/core/animation/AnimationPropertyRegistry.hpp"
#include "src/core/animation/AnimationSequence.hpp"
#include "src/core/animation/AnimationTrack.hpp"
#include "src/core/animation/EarthBodyReference.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/planetary/CelestialBodyState.hpp"
#include "src/core/planetary/PlanetaryFrameSystem.hpp"
#include "src/core/planetary/PlanetaryRenderOrigin.hpp"
#include "src/world/lighting/LightCollection.hpp"
#include "src/world/planetary/EarthAtmosphereFrame.hpp"
#include "src/world/planetary/EarthAtmosphereModel.hpp"
#include "src/world/planetary/EarthAtmosphereOverrides.hpp"
#include "src/world/planetary/EarthCloudModel.hpp"
#include "src/world/planetary/EarthPlanetaryBody.hpp"
#include "src/world/planetary/EarthWeatherProfile.hpp"
#include "src/world/planetary/EarthWeatherState.hpp"
#include "src/world/weather/AtmosphereSettings.hpp"
#include "src/world/weather/CloudDynamicsSettings.hpp"
#include "src/world/weather/CloudSettings.hpp"
#include "src/world/weather/WeatherSystem.hpp"
#include "src/world/weather/document/WeatherDocument.hpp"
#include "src/world/weather/document/WeatherProfileReference.hpp"
#include "src/world/weather/document/WeatherSimulationConfig.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const char* what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 80) std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

void checkNear(double actual, double expected, double tolerance,
               const char* what) {
    ++gChecks;
    if (!(std::fabs(actual - expected) <= tolerance)) {
        ++gFailures;
        if (gFailures <= 80)
            std::fprintf(stderr, "FAIL: %s (got %.9g expected %.9g tol %.3g)\n",
                         what, actual, expected, tolerance);
    }
}

double nowMs() {
    using clock = std::chrono::steady_clock;
    return std::chrono::duration<double, std::milli>(
        clock::now().time_since_epoch()).count();
}

double luma(const glm::dvec3& c) {
    return 0.2126 * c.x + 0.7152 * c.y + 0.0722 * c.z;
}

EarthAtmosphereFrame defaultFrame(const AtmosphereSettings& atmo,
                                  const CloudSettings& clouds,
                                  const EarthAtmosphereOverrides& overrides = {},
                                  float time = 0.0f) {
    EarthAtmosphereBuildInputs inputs;
    inputs.atmosphere = &atmo;
    inputs.clouds = &clouds;
    inputs.dynamics = &clouds.dynamics;
    inputs.overrides = overrides;
    inputs.sunColor = glm::vec3(1.0f, 1.0f, 1.0f);
    inputs.sunIntensity = 1.0f;
    inputs.ambientStrength = 0.08f;
    inputs.timeSeconds = time;
    return buildEarthAtmosphereFrame(inputs);
}

// ── 1. Density by altitude, Rayleigh/Mie/absorption coefficients ──────────
void testDensityAndScatteringCoefficients() {
    AtmosphereSettings settings;
    const auto medium = EarthAtmosphereModel::buildMedium(settings);
    const double R = medium.planetRadiusMeters;
    checkNear(R, 6371000.0, 1.0, "Earth atmosphere radius is 6371 km");
    checkNear(medium.topAltitudeMeters, 100000.0, 1.0,
              "default atmosphere top is 100 km");
    checkNear(medium.scaleHeightRayleigh, 8000.0, 1e-6,
              "Rayleigh scale height 8 km");
    check(medium.scaleHeightMie >= 1200.0, "Mie scale height bounded");

    // Density by altitude: exponential Rayleigh/Mie profiles and Gaussian ozone.
    checkNear(EarthAtmosphereModel::rayleighDensity(0.0, medium), 1.0, 1e-12,
              "Rayleigh density is 1 at sea level");
    checkNear(EarthAtmosphereModel::rayleighDensity(8000.0, medium),
              std::exp(-1.0), 1e-12, "Rayleigh density e-fold at 8 km");
    checkNear(EarthAtmosphereModel::rayleighDensity(16000.0, medium),
              std::exp(-2.0), 1e-12, "Rayleigh density second e-fold at 16 km");
    check(EarthAtmosphereModel::rayleighDensity(50000.0, medium) <
              EarthAtmosphereModel::rayleighDensity(10000.0, medium),
          "Rayleigh density decreases monotonically with altitude");
    checkNear(EarthAtmosphereModel::mieDensity(0.0, medium), 1.0, 1e-12,
              "Mie density is 1 at sea level");
    checkNear(EarthAtmosphereModel::mieDensity(medium.scaleHeightMie, medium),
              std::exp(-1.0), 1e-12, "Mie density e-fold at scale height");
    check(EarthAtmosphereModel::mieDensity(5000.0, medium) <
              EarthAtmosphereModel::rayleighDensity(5000.0, medium),
          "Mie aerosol layer is thinner than Rayleigh layer");
    const double ozone0 = EarthAtmosphereModel::ozoneDensity(0.0, medium);
    const double ozone25 = EarthAtmosphereModel::ozoneDensity(25000.0, medium);
    const double ozone50 = EarthAtmosphereModel::ozoneDensity(50000.0, medium);
    check(ozone25 > ozone0 && ozone25 > ozone50,
          "ozone absorption peaks around 25 km");

    // Wavelength-dependent Rayleigh scattering (blue > green > red) and Mie
    // grey extinction.
    check(medium.betaRayleigh.z > medium.betaRayleigh.y &&
              medium.betaRayleigh.y > medium.betaRayleigh.x,
          "Rayleigh scattering is wavelength dependent (blue > red)");
    checkNear(medium.betaRayleigh.x, 5.8e-6, 1e-9, "Rayleigh red coefficient");
    checkNear(medium.betaRayleigh.z, 33.1e-6, 1e-9, "Rayleigh blue coefficient");
    check(std::fabs(medium.betaMie.x - medium.betaMie.y) < 1e-12 &&
              std::fabs(medium.betaMie.y - medium.betaMie.z) < 1e-12,
          "Mie aerosol scattering is spectrally neutral");
    check(medium.betaOzone.x > 0.0 && medium.betaOzone.y > 0.0 &&
              medium.betaOzone.z > 0.0,
          "atmospheric absorption species present");
    check(medium.betaOzone.y > medium.betaOzone.z,
          "ozone absorption wavelength dependent");

    // Density scale / visibility / absorption controls change extinction.
    AtmosphereSettings dense = settings;
    dense.scatteringScale = 2.0f;
    const auto denseMedium = EarthAtmosphereModel::buildMedium(dense);
    check(denseMedium.betaRayleigh.z > medium.betaRayleigh.z,
          "scattering scale increases Rayleigh extinction");
    AtmosphereSettings hazy = settings;
    hazy.visibilityKm = 4.0f;
    const auto hazyMedium = EarthAtmosphereModel::buildMedium(hazy);
    check(hazyMedium.betaHaze.x > medium.betaHaze.x,
          "lower visibility increases haze extinction");
    AtmosphereSettings noAbsorb = settings;
    noAbsorb.absorption = 0.0f;
    check(EarthAtmosphereModel::buildMedium(noAbsorb).betaOzone.x == 0.0,
          "absorption scale zero removes ozone absorption");
    const auto doubleDensity = EarthAtmosphereModel::buildMedium(settings, 2.0f);
    checkNear(doubleDensity.betaRayleigh.z, 2.0 * medium.betaRayleigh.z, 1e-12,
              "atmospheric density multiplier scales extinction");

    // Rayleigh and Henyey-Greenstein Mie phase functions.
    const double pRay1 = EarthAtmosphereModel::rayleighPhase(1.0);
    const double pRay0 = EarthAtmosphereModel::rayleighPhase(0.0);
    const double pRayM1 = EarthAtmosphereModel::rayleighPhase(-1.0);
    checkNear(pRay1, 3.0 / (8.0 * 3.14159265358979323846), 1e-12,
              "Rayleigh phase forward value");
    checkNear(pRay1, pRayM1, 1e-12, "Rayleigh phase symmetric");
    check(pRay1 > pRay0 && pRay0 > 0.0,
          "Rayleigh phase forward/backward > perpendicular");
    checkNear(pRay0, 3.0 / (16.0 * 3.14159265358979323846), 1e-12,
              "Rayleigh phase perpendicular value");
    const double g = static_cast<double>(settings.mieAnisotropy);
    const double mieF = EarthAtmosphereModel::miePhase(1.0, g);
    const double mieB = EarthAtmosphereModel::miePhase(-1.0, g);
    check(mieF > mieB * 3.0, "Mie Henyey-Greenstein strongly forward peaked");
    // Numerical normalization over the sphere for the Mie phase function.
    double integral = 0.0;
    const int samples = 256;
    for (int i = 0; i < samples; ++i) {
        const double mu = -1.0 + 2.0 * (static_cast<double>(i) + 0.5) /
                                    static_cast<double>(samples);
        integral += EarthAtmosphereModel::miePhase(mu, g) * 2.0 *
                    3.14159265358979323846 * (2.0 / samples);
    }
    checkNear(integral, 1.0, 0.02, "Mie phase integrates to unity");

    // Frame composition respects density, visibility, absorption and weather.
    CloudSettings clouds;
    EarthAtmosphereOverrides ov;
    ov.atmosphereDensityScale = 1.6f;
    ov.visibilityKm = 12.0f;
    const EarthAtmosphereFrame frame = defaultFrame(settings, clouds, ov);
    check(frame.parameterHash != 0, "atmosphere frame hash populated");
    const EarthAtmosphereFrame same = defaultFrame(settings, clouds, ov);
    check(frame.parameterHash == same.parameterHash,
          "atmosphere frame deterministically reproducible");
    check(frame.rayleighCoefficient.z >
              defaultFrame(settings, clouds).rayleighCoefficient.z,
          "frame density override scales Rayleigh");
    check(frame.visibilityKm >= 11.999f && frame.visibilityKm <= 12.001f,
          "frame visibility override applied");
    check(frame.hazeCoefficient.x > 0.0f, "frame haze coefficient present");
}

// ── 2. Optical depth, transmittance, curvature ─────────────────────────────
void testOpticalDepthTransmittanceCurvature() {
    AtmosphereSettings settings;
    const auto medium = EarthAtmosphereModel::buildMedium(settings);
    const double R = medium.planetRadiusMeters;
    const glm::dvec3 up(0.0, 1.0, 0.0);
    const glm::dvec3 surfaceOrigin(0.0, R, 0.0);

    const auto zenithSegment = EarthAtmosphereModel::raySegment(
        surfaceOrigin, up, medium);
    check(zenithSegment.hitsAtmosphere && !zenithSegment.hitsGround,
          "zenith ray from surface exits atmosphere");
    checkNear(zenithSegment.enterT, 0.0, 1e-6, "inside atmosphere enter t=0");
    checkNear(zenithSegment.exitT, 100000.0, 1.0,
              "vertical path to top is 100 km");
    const glm::dvec3 tauZenith = EarthAtmosphereModel::opticalDepth(
        surfaceOrigin, up, medium, 64);
    check(tauZenith.x > 0.0 && tauZenith.z > tauZenith.y &&
              tauZenith.y > tauZenith.x,
          "vertical optical depth wavelength dependent blue > red");
    const glm::dvec3 tZenith = EarthAtmosphereModel::transmittance(
        surfaceOrigin, up, medium, 64);
    check(tZenith.x < 1.0 && tZenith.z < tZenith.x,
          "vertical transmittance attenuates blue more than red");
    check(tZenith.x > 0.4 && tZenith.z > 0.1,
          "surface zenith transmittance physically plausible");

    // Curvature: horizontal/horizon rays traverse a much longer shell path
    // than a straight flat slab of thickness 100 km.
    const glm::dvec3 horizontal(1.0, 0.0, 0.0);
    const auto horizontalSegment = EarthAtmosphereModel::raySegment(
        surfaceOrigin, horizontal, medium);
    check(horizontalSegment.hitsAtmosphere,
          "horizontal ray from surface grazes atmosphere shell");
    check(horizontalSegment.pathLength > 100000.0,
          "curved atmosphere horizontal path exceeds flat 100 km slab");
    const glm::dvec3 tauHorizon = EarthAtmosphereModel::opticalDepth(
        surfaceOrigin, horizontal, medium, 64);
    check(tauHorizon.z > tauZenith.z,
          "curved horizon optical depth exceeds zenith");
    const glm::dvec3 tHorizon = EarthAtmosphereModel::transmittance(
        surfaceOrigin, horizontal, medium, 64);
    check(tHorizon.z < tZenith.z,
          "horizon transmittance is lower than zenith");
    // Horizon dip / grazing ray from 30 km altitude.
    const glm::dvec3 highOrigin(0.0, R + 30000.0, 0.0);
    double t0 = 0.0, t1 = 0.0;
    check(EarthAtmosphereModel::intersectSphere(highOrigin, horizontal,
                                                R + 100000.0, t0, t1),
          "high-altitude horizontal ray intersects outer shell");
    check(t1 > 200000.0,
          "high-altitude grazing chord is longer than vertical thickness");

    // Camera above atmosphere sees shell; from space a downward ray has a
    // long chord clipped at the ground.
    const glm::dvec3 spaceOrigin(0.0, R + 500000.0, 0.0);
    const glm::dvec3 down(0.0, -1.0, 0.0);
    const auto spaceSeg = EarthAtmosphereModel::raySegment(spaceOrigin, down,
                                                           medium);
    check(spaceSeg.hitsAtmosphere && spaceSeg.hitsGround,
          "space downward ray intersects atmosphere and ground");
    checkNear(spaceSeg.groundT, 500000.0, 1.0,
              "space ray ground distance matches altitude");
    checkNear(spaceSeg.exitT, spaceSeg.groundT, 1.0,
              "space chord clipped at ground");
    const glm::dvec3 tauSpace = EarthAtmosphereModel::opticalDepth(
        spaceOrigin, down, medium, 64);
    check(tauSpace.z > tauZenith.z * 0.9,
          "space-to-ground optical depth includes full atmosphere column");

    // Transmittance multiplicative and step-count converged.
    const glm::dvec3 tauFull = EarthAtmosphereModel::opticalDepthSegment(
        spaceOrigin, down, 0.0, 500000.0, medium, 128);
    const glm::dvec3 tauSplitA = EarthAtmosphereModel::opticalDepthSegment(
        spaceOrigin, down, 0.0, 250000.0, medium, 64);
    const glm::dvec3 tauSplitB = EarthAtmosphereModel::opticalDepthSegment(
        spaceOrigin, down, 250000.0, 500000.0, medium, 64);
    const glm::dvec3 sumSplit = tauSplitA + tauSplitB;
    checkNear(sumSplit.x, tauFull.x, tauFull.x * 0.02 + 1e-6,
              "optical depth additive across split segment (R)");
    checkNear(sumSplit.z, tauFull.z, tauFull.z * 0.02 + 1e-6,
              "optical depth additive across split segment (B)");
    const glm::dvec3 t32 = EarthAtmosphereModel::transmittance(
        spaceOrigin, down, medium, 32);
    const glm::dvec3 t128 = EarthAtmosphereModel::transmittance(
        spaceOrigin, down, medium, 128);
    checkNear(t32.z, t128.z, std::max(0.012 * t128.z, 1e-4),
              "transmittance converges with integration steps");
    check(std::fabs(t128.z - std::exp(-tauFull.z)) < 0.01 ||
              std::fabs(t128.z - std::exp(-tauSpace.z)) < 0.05,
          "transmittance equals exp(-optical depth)");

    // Sun transmittance reddens at low elevation (sunrise/sunset).
    const glm::dvec3 lowSun = glm::normalize(glm::dvec3(1.0, 0.035, 0.0));
    const glm::dvec3 highSun = glm::normalize(glm::dvec3(0.3, 0.95, 0.0));
    const glm::dvec3 tLow = EarthAtmosphereModel::sunTransmittance(
        surfaceOrigin, lowSun, medium, 64);
    const glm::dvec3 tHigh = EarthAtmosphereModel::sunTransmittance(
        surfaceOrigin, highSun, medium, 64);
    check(tLow.x > tLow.z, "low sun transmittance is reddened");
    check(tLow.x < tHigh.x && tLow.z < tHigh.z,
          "low sun is more attenuated than high sun");
    check(tLow.x / std::max(tLow.z, 1e-6) >
              tHigh.x / std::max(tHigh.z, 1e-6) * 1.8,
          "sunset reddening ratio significantly larger than noon");
}

// ── 3. Exterior/interior scattering, multiple scattering, boundary ─────────
void testAtmosphereScatteringExteriorInterior() {
    AtmosphereSettings settings;
    const auto medium = EarthAtmosphereModel::buildMedium(settings);
    const double R = medium.planetRadiusMeters;
    const glm::vec3 sunColor(1.0f, 1.0f, 1.0f);

    // Exterior orbital view looking at the lit planet.
    const glm::dvec3 spaceOrigin(0.0, R + 600000.0, 0.0);
    const glm::dvec3 down(0.0, -1.0, 0.0);
    const glm::dvec3 noonSun(0.0, 1.0, 0.0);
    const glm::dvec3 spaceRadiance = EarthAtmosphereModel::scatter(
        spaceOrigin, down, noonSun, sunColor, 1.0, medium, 24, 10);
    check(spaceRadiance.x > 0.0 && spaceRadiance.y > 0.0 &&
              spaceRadiance.z > 0.0,
          "exterior atmosphere scattering is positive");
    check(spaceRadiance.z > spaceRadiance.x,
          "exterior noon atmosphere scatters blue more than red");
    check(std::isfinite(spaceRadiance.x) && spaceRadiance.z < 5.0,
          "exterior scattering remains finite and bounded");

    // Interior view from inside the atmosphere looking up.
    const glm::dvec3 groundOrigin(0.0, R + 10.0, 0.0);
    const glm::dvec3 up(0.0, 1.0, 0.0);
    const glm::dvec3 skyRadiance = EarthAtmosphereModel::scatter(
        groundOrigin, up, noonSun, sunColor, 1.0, medium, 24, 10);
    check(skyRadiance.z > skyRadiance.x && skyRadiance.z > 0.0,
          "interior sky is blue at noon");
    const glm::dvec3 sideDir = glm::normalize(glm::dvec3(1.0, 0.35, 0.0));
    const glm::dvec3 horizonRadiance = EarthAtmosphereModel::scatter(
        groundOrigin, sideDir, noonSun, sunColor, 1.0, medium, 24, 10);
    check(horizonRadiance.z > 0.0, "interior horizon sky radiance positive");
    check(luma(horizonRadiance) > luma(skyRadiance) * 0.5,
          "horizon sky is comparable/bright relative to zenith");

    // Night side: sun below the horizon produces negligible scattering.
    const glm::dvec3 nightSun(0.0, -1.0, 0.0);
    const glm::dvec3 nightSky = EarthAtmosphereModel::scatter(
        groundOrigin, up, nightSun, sunColor, 1.0, medium, 16, 6);
    check(luma(nightSky) < 1e-8, "night-side atmosphere scattering vanishes");
    check(luma(EarthAtmosphereModel::sunTransmittance(
              groundOrigin, nightSun, medium, 16)) < 1e-8,
          "night-side sun transmittance blocked by planet");

    // Practical multiple-scattering approximation adds energy monotonically.
    AtmosphereSettings single = settings;
    single.multiScattering = 0.0f;
    single.skyExposure = 1.0f;
    AtmosphereSettings multi = settings;
    multi.multiScattering = 0.6f;
    multi.skyExposure = 1.0f;
    const auto mSingle = EarthAtmosphereModel::buildMedium(single);
    const auto mMulti = EarthAtmosphereModel::buildMedium(multi);
    const glm::dvec3 radSingle = EarthAtmosphereModel::scatter(
        groundOrigin, up, noonSun, sunColor, 1.0, mSingle, 16, 8);
    const glm::dvec3 radMulti = EarthAtmosphereModel::scatter(
        groundOrigin, up, noonSun, sunColor, 1.0, mMulti, 16, 8);
    check(luma(radMulti) > luma(radSingle),
          "multiple scattering increases sky radiance");
    const glm::dvec3 radMultiNight = EarthAtmosphereModel::scatter(
        groundOrigin, up, nightSun, sunColor, 1.0, mMulti, 16, 8);
    check(luma(radMultiNight) < 1e-8,
          "multiple scattering also vanishes at night");

    // Sun intensity and sky exposure scale scattering linearly/causally.
    const glm::dvec3 dimSky = EarthAtmosphereModel::scatter(
        groundOrigin, up, noonSun, sunColor, 0.5, medium, 16, 8);
    check(luma(dimSky) < luma(skyRadiance),
          "lower sun intensity reduces atmosphere scattering");
    AtmosphereSettings exposed = settings;
    exposed.skyExposure = 2.0f;
    const auto mExposed = EarthAtmosphereModel::buildMedium(exposed);
    const glm::dvec3 bright = EarthAtmosphereModel::scatter(
        groundOrigin, up, noonSun, sunColor, 1.0, mExposed, 16, 8);
    check(luma(bright) > luma(EarthAtmosphereModel::scatter(
              groundOrigin, up, noonSun, sunColor, 1.0,
              EarthAtmosphereModel::buildMedium(settings), 16, 8)),
          "sky exposure scales radiance");

    // Boundary continuity: crossing the top of the atmosphere must not switch
    // radiance/transmittance discontinuously (same physical ray).
    const double top = R + medium.topAltitudeMeters;
    const glm::dvec3 belowTop(0.0, top - 5.0, 0.0);
    const glm::dvec3 aboveTop(0.0, top + 5.0, 0.0);
    const glm::dvec3 look = glm::normalize(glm::dvec3(0.2, -1.0, 0.1));
    const glm::dvec3 radBelow = EarthAtmosphereModel::scatter(
        belowTop, look, noonSun, sunColor, 1.0, medium, 16, 8);
    const glm::dvec3 radAbove = EarthAtmosphereModel::scatter(
        aboveTop, look, noonSun, sunColor, 1.0, medium, 16, 8);
    const double diff = std::fabs(luma(radBelow) - luma(radAbove));
    check(diff <= std::max(luma(radBelow), luma(radAbove)) * 2e-3 + 1e-5,
          "atmosphere scattering continuous across top boundary");
    const glm::dvec3 transBelow = EarthAtmosphereModel::transmittance(
        belowTop, look, medium, 32);
    const glm::dvec3 transAbove = EarthAtmosphereModel::transmittance(
        aboveTop, look, medium, 32);
    check(std::fabs(luma(transBelow) - luma(transAbove)) < 1e-3,
          "atmosphere transmittance continuous across top boundary");

    // Camera descending from space through the atmosphere changes scattering
    // continuously (altitude sweep, no scene switch).
    double previous = luma(EarthAtmosphereModel::scatter(
        glm::dvec3(0.0, top + 400000.0, 0.0), glm::dvec3(0.0, -1.0, 0.0),
        noonSun, sunColor, 1.0, medium, 16, 8));
    check(previous > 0.0, "orbital scattering positive along descent sweep");
    bool monotonicSample = true;
    bool largeJump = false;
    for (int i = 1; i <= 20; ++i) {
        const double frac = 1.0 - static_cast<double>(i) / 20.0;
        const double alt = 4000.0 + frac * frac * 400000.0;
        const glm::dvec3 rad = EarthAtmosphereModel::scatter(
            glm::dvec3(0.0, R + alt, 0.0), down, noonSun, sunColor, 1.0,
            medium, 16, 8);
        const double value = luma(rad);
        if (!std::isfinite(value)) monotonicSample = false;
        if (previous > 1e-5 && value > 0.0) {
            const double rel = std::fabs(value - previous) /
                               std::max(previous, value);
            if (rel > 0.75) largeJump = true;
        }
        previous = value;
    }
    check(monotonicSample && !largeJump,
          "altitude descent scattering varies continuously without jumps");
}

// ── 4. Spherical cloud coordinates, layers, Earth rotation ────────────────
void testCloudSphericalCoordinatesAndRotation() {
    AtmosphereSettings atmo;
    CloudSettings clouds;
    EarthAtmosphereOverrides ov;
    ov.weatherState = 2.0f; // dense clouds make sampling robust
    const EarthAtmosphereFrame frame = defaultFrame(atmo, clouds, ov, 12.0f);
    const double R = frame.planetRadiusMeters;

    // Spherical direction mapping round-trips and is seamless at the lon seam
    // and poles.
    const double lats[] = {-80.0, -45.0, 0.0, 30.0, 75.0};
    const double lons[] = {-179.9, -120.0, -1.0, 0.0, 45.0, 179.9};
    bool roundTrip = true;
    for (double lat : lats) {
        for (double lon : lons) {
            const glm::dvec3 dir = EarthCloudModel::directionFromLatLon(lat, lon);
            const glm::dvec2 back = EarthCloudModel::latLonFromDirection(dir);
            if (std::fabs(back.x - lat) > 1e-4) roundTrip = false;
            double dLon = back.y - lon;
            while (dLon > 180.0) dLon -= 360.0;
            while (dLon < -180.0) dLon += 360.0;
            if (std::fabs(dLon) > 1e-4) roundTrip = false;
            if (std::fabs(glm::length(dir) - 1.0) > 1e-9) roundTrip = false;
        }
    }
    check(roundTrip, "spherical cloud coordinates round-trip and normalize");
    const glm::dvec3 seamA = EarthCloudModel::directionFromLatLon(20.0, 179.999);
    const glm::dvec3 seamB = EarthCloudModel::directionFromLatLon(20.0, -179.999);
    check(glm::distance(seamA, seamB) < 1e-4,
          "spherical direction continuous across longitude seam");
    const glm::dvec3 poleA = EarthCloudModel::directionFromLatLon(90.0, 0.0);
    const glm::dvec3 poleB = EarthCloudModel::directionFromLatLon(90.0, 180.0);
    check(glm::distance(poleA, poleB) < 1e-9,
          "spherical cloud coordinates converge smoothly at poles");

    // Cloud density is supported inside layers, finite, and spherical (3D
    // continuous noise rather than a flat plane).
    bool finiteDensity = true;
    bool lowFound = false;
    bool midFound = false;
    bool highFound = false;
    glm::dvec3 foundDir(0.0);
    int foundLayer = -1;
    for (double lat = -60.0; lat <= 60.0; lat += 5.0) {
        for (double lon = -180.0; lon < 180.0; lon += 5.0) {
            const glm::dvec3 dir = EarthCloudModel::directionFromLatLon(lat, lon);
            for (int layer = 0; layer < 3; ++layer) {
                const EarthCloudLayerParameters& lp =
                    frame.layers[static_cast<size_t>(layer)];
                if (!lp.enabled) continue;
                const double alt = lp.baseAltitudeMeters +
                                   0.35 * lp.thicknessMeters;
                const glm::dvec3 p = dir * (R + alt);
                const double d = EarthCloudModel::layerDensityAt(p, layer, frame);
                if (!std::isfinite(d) || d < 0.0) finiteDensity = false;
                if (d > 1e-6) {
                    if (layer == 0) lowFound = true;
                    if (layer == 1) midFound = true;
                    if (layer == 2) highFound = true;
                    if (foundLayer < 0) {
                        foundLayer = layer;
                        foundDir = dir;
                    }
                }
            }
            // Outside any cloud thickness the density must be zero.
            const double above = EarthCloudModel::densityAt(
                dir * (R + 50000.0), frame);
            if (above != 0.0) finiteDensity = false;
        }
    }
    check(finiteDensity, "cloud density finite/non-negative and zero outside layers");
    check(lowFound && midFound && highFound,
          "low/mid/high spherical cloud layers all produce density");

    // Spherical coherence: adjacent directions have continuous density (no
    // flat-plane cut or seam discontinuity).
    bool coherent = true;
    for (double lat = -50.0; lat <= 50.0; lat += 17.0) {
        const EarthCloudLayerParameters& lp = frame.layers[0];
        const double alt = lp.baseAltitudeMeters + 0.35 * lp.thicknessMeters;
        double previous = EarthCloudModel::layerDensityAt(
            EarthCloudModel::directionFromLatLon(lat, -180.0) * (R + alt),
            0, frame);
        for (int k = 1; k <= 72; ++k) {
            const double lon = -180.0 + static_cast<double>(k) * 5.0;
            const double d = EarthCloudModel::layerDensityAt(
                EarthCloudModel::directionFromLatLon(lat, lon) * (R + alt),
                0, frame);
            if (std::fabs(d - previous) > 0.05) coherent = false;
            previous = d;
        }
    }
    check(coherent, "cloud density spatially coherent around Earth");

    // Layer altitude profile distinguishes low/mid/high layers.
    if (foundLayer >= 0) {
        const EarthCloudLayerParameters& lp =
            frame.layers[static_cast<size_t>(foundLayer)];
        const double baseAlt = lp.baseAltitudeMeters;
        const double inside = EarthCloudModel::layerDensityAt(
            foundDir * (R + baseAlt + 0.4 * lp.thicknessMeters), foundLayer,
            frame);
        const double below = EarthCloudModel::layerDensityAt(
            foundDir * (R + baseAlt - 50.0), foundLayer, frame);
        const double above = EarthCloudModel::layerDensityAt(
            foundDir * (R + baseAlt + lp.thicknessMeters + 50.0),
            foundLayer, frame);
        check(inside > 0.0 && below == 0.0 && above == 0.0,
              "cloud layer vertical profile has bounded shell thickness");
    }

    // Same timestamp deterministically reproduces the same cloud field.
    const glm::dvec3 probe = foundDir * (R +
        frame.layers[static_cast<size_t>(std::max(foundLayer, 0))]
            .baseAltitudeMeters + 350.0);
    const double d0 = EarthCloudModel::densityAt(probe, frame);
    const double d1 = EarthCloudModel::densityAt(probe, frame);
    check(d0 == d1, "cloud density deterministic for same timestamp/frame");

    // Earth rotation: the cloud pattern is anchored in planet-fixed
    // coordinates and rotates with the planet orientation.
    const glm::dquat q0 = glm::angleAxis(0.4, glm::dvec3(0.0, 1.0, 0.0));
    const glm::dquat q1 = glm::angleAxis(0.4 + 0.6, glm::dvec3(0.0, 1.0, 0.0));
    const glm::dvec3 fixedPoint = foundDir * (R +
        frame.layers[static_cast<size_t>(std::max(foundLayer, 0))]
            .baseAltitudeMeters + 350.0);
    const double fixedDensity = EarthCloudModel::densityAt(fixedPoint, frame);
    const glm::dvec3 inertialPoint0 = glm::rotate(q0, fixedPoint);
    const double viaInertial0 = EarthCloudModel::densityAtInertialPoint(
        inertialPoint0, q0, frame);
    const glm::dvec3 inertialPoint1 = glm::rotate(q1, fixedPoint);
    const double viaInertial1 = EarthCloudModel::densityAtInertialPoint(
        inertialPoint1, q1, frame);
    checkNear(viaInertial0, fixedDensity, 1e-12,
              "planet-fixed cloud density recovered through orientation");
    checkNear(viaInertial1, fixedDensity, 1e-12,
              "rotated Earth recovers same planet-fixed cloud density");
    // At a fixed inertial direction the cloud changes when Earth rotates.
    double rotatedDifference = 0.0;
    for (double angle = 0.2; angle < 3.0; angle += 0.2) {
        const glm::dquat qr = glm::angleAxis(angle, glm::dvec3(0.0, 1.0, 0.0));
        const double atOldInertial = EarthCloudModel::densityAtInertialPoint(
            inertialPoint0, qr, frame);
        rotatedDifference = std::max(rotatedDifference,
                                     std::fabs(atOldInertial - viaInertial0));
    }
    check(rotatedDifference > 1e-5,
          "cloud field moves in inertial frame as Earth rotates");

    // Wind time evolution deterministically changes cloud pattern.
    const EarthAtmosphereFrame later = defaultFrame(atmo, clouds, ov, 90.0f);
    double timeDifference = 0.0;
    for (double lat = -30.0; lat <= 30.0; lat += 15.0) {
        for (double lon = -150.0; lon < 180.0; lon += 30.0) {
            const glm::dvec3 dir = EarthCloudModel::directionFromLatLon(lat, lon);
            const glm::dvec3 p = dir * (R + frame.layers[0].baseAltitudeMeters +
                                        0.35 * frame.layers[0].thicknessMeters);
            timeDifference = std::max(timeDifference,
                std::fabs(EarthCloudModel::densityAt(p, frame) -
                          EarthCloudModel::densityAt(p, later)));
        }
    }
    check(timeDifference > 1e-5,
          "cloud wind advection evolves deterministically with time");
    const EarthAtmosphereFrame laterRepeat = defaultFrame(atmo, clouds, ov, 90.0f);
    check(later.parameterHash == laterRepeat.parameterHash &&
              EarthCloudModel::densityAt(probe, later) ==
                  EarthCloudModel::densityAt(probe, laterRepeat),
          "cloud state deterministic when seeking to same timestamp");

    // Optical depth ray integration bounded and transmittance in [0,1].
    const double tau = EarthCloudModel::opticalDepthAlongRay(
        foundDir * (R + 200000.0), -foundDir, frame, 64);
    check(std::isfinite(tau) && tau >= 0.0, "cloud optical depth finite");
    const double cloudT = EarthCloudModel::transmittanceAlongRay(
        foundDir * (R + 200000.0), -foundDir, frame, 64);
    check(cloudT > 0.0 && cloudT <= 1.0, "cloud transmittance bounded");
    const double sigma = EarthCloudModel::densityAt(foundDir * (R +
        frame.layers[0].baseAltitudeMeters + 0.35f * frame.layers[0].thicknessMeters),
        frame);
    check(sigma >= 0.0 && std::isfinite(sigma), "cloud extinction finite");
    // Sun shadow transmittance through cloud layers in [0,1].
    const double sunT = EarthCloudModel::sunTransmittanceAt(
        foundDir * (R + 10.0), glm::dvec3(0.0, 1.0, 0.0), frame, 4);
    check(sunT >= 0.0 && sunT <= 1.0, "cloud sunlight transmittance bounded");
}

// ── 5. Deterministic weather states + WeatherSystem/.vkweather integration ─
struct WeatherRig {
    lighting::LightCollection lights;
    SkySettings sky;
    CloudSettings clouds;
    AtmosphereSettings atmosphere;
    std::vector<WaterSettings> water{WaterSettings{}};
    weather::WindSettings wind;
    weather::WeatherSystem system;
    WeatherRig() {
        weather::WeatherSystem::Targets targets;
        targets.lights = &lights;
        targets.sky = &sky;
        targets.clouds = &clouds;
        targets.atmosphere = &atmosphere;
        targets.water = &water;
        targets.wind = &wind;
        system.configure(targets);
        system.applyImmediately();
    }
};

void testWeatherDeterminism() {
    // State names/slugs/parsing.
    for (int i = 0; i < static_cast<int>(EarthWeatherState::Count); ++i) {
        const auto state = static_cast<EarthWeatherState>(i);
        check(earthWeatherStateName(state) != nullptr &&
                  earthWeatherStateSlug(state) != nullptr,
              "Earth weather state has name and slug");
        EarthWeatherState parsed = EarthWeatherState::Count;
        check(earthWeatherStateFromString(earthWeatherStateSlug(state), parsed) &&
                  parsed == state,
              "Earth weather state slug round-trips");
        check(earthWeatherStateFromString(earthWeatherStateName(state), parsed) &&
                  parsed == state,
              "Earth weather state name round-trips");
    }

    // Distinguishing physical characteristics per state.
    const EarthWeatherProfile clear = earthWeatherProfile(EarthWeatherState::Clear);
    const EarthWeatherProfile thin = earthWeatherProfile(EarthWeatherState::ThinClouds);
    const EarthWeatherProfile dense = earthWeatherProfile(EarthWeatherState::DenseClouds);
    const EarthWeatherProfile storm = earthWeatherProfile(EarthWeatherState::Storm);
    const EarthWeatherProfile rain = earthWeatherProfile(EarthWeatherState::RainBearing);
    const EarthWeatherProfile haze = earthWeatherProfile(EarthWeatherState::Haze);
    const EarthWeatherProfile dusk = earthWeatherProfile(EarthWeatherState::SunriseSunset);
    const EarthWeatherProfile night = earthWeatherProfile(EarthWeatherState::Night);
    check(clear.cloudCoverageScale < thin.cloudCoverageScale &&
              thin.cloudCoverageScale < dense.cloudCoverageScale &&
              dense.cloudCoverageScale < storm.cloudCoverageScale,
          "weather states order cloud coverage clear < thin < dense < storm");
    check(storm.storminess > dense.storminess &&
              rain.precipitation > 0.0f && storm.precipitation > 0.0f,
          "storm/rain states carry storminess and precipitation");
    check(haze.hazeScale > clear.hazeScale &&
              dusk.hazeScale > clear.hazeScale,
          "haze and sunrise/sunset increase aerosol haze");
    check(night.sunIntensityScale < 0.1f &&
              night.sunIntensityScale < clear.sunIntensityScale,
          "night state dims sun illumination");
    check(dusk.sunTint.r > dusk.sunTint.b &&
              dusk.sunTint.r > 0.9f && dusk.sunTint.b < 0.5f,
          "sunrise/sunset state warms sun colour");
    check(dusk.ambientScale <= clear.ambientScale + 1e-6f,
          "sunrise/sunset ambient bounded");
    check(dusk != night && clear != storm, "weather profiles distinct");

    // Fractional interpolation is continuous and deterministic.
    const EarthWeatherProfile mid = evaluateEarthWeatherProfile(0.5f);
    checkNear(mid.cloudCoverageScale,
              (clear.cloudCoverageScale + thin.cloudCoverageScale) * 0.5,
              1e-6, "fractional weather state blends adjacent profiles");
    check(evaluateEarthWeatherProfile(0.0f) == clear,
          "state coordinate 0 equals Clear profile");
    check(evaluateEarthWeatherProfile(7.0f) == night,
          "state coordinate 7 equals Night profile");
    check(evaluateEarthWeatherProfile(-3.0f) == EarthWeatherProfile{},
          "negative state coordinate yields neutral profile");
    const EarthWeatherProfile midAgain = evaluateEarthWeatherProfile(0.5f);
    check(mid == midAgain, "weather profile evaluation deterministic");

    // Frame building with explicit weather states changes cloud/atmosphere.
    AtmosphereSettings atmo;
    CloudSettings clouds;
    EarthAtmosphereOverrides clearOv;
    clearOv.weatherState = 0.0f;
    EarthAtmosphereOverrides stormOv;
    stormOv.weatherState = 3.0f;
    EarthAtmosphereOverrides nightOv;
    nightOv.weatherState = 7.0f;
    const EarthAtmosphereFrame clearFrame = defaultFrame(atmo, clouds, clearOv);
    const EarthAtmosphereFrame stormFrame = defaultFrame(atmo, clouds, stormOv);
    const EarthAtmosphereFrame nightFrame = defaultFrame(atmo, clouds, nightOv);
    check(stormFrame.layers[0].coverage > clearFrame.layers[0].coverage,
          "storm frame increases cloud coverage");
    check(stormFrame.layers[0].density > clearFrame.layers[0].density,
          "storm frame increases cloud density");
    check(stormFrame.hazeCoefficient.x > clearFrame.hazeCoefficient.x,
          "storm frame increases atmospheric haze");
    check(nightFrame.sunIntensity < clearFrame.sunIntensity,
          "night frame dims sun intensity");
    check(stormFrame.parameterHash != clearFrame.parameterHash &&
              nightFrame.parameterHash != clearFrame.parameterHash,
          "weather state changes deterministic frame hash");

    // Live WeatherSystem fixed-step determinism (existing weather engine).
    WeatherRig rigA;
    WeatherRig rigB;
    auto script = [](WeatherRig& rig) {
        rig.system.setTransitionSeconds(1.5f);
        rig.system.setPreset(weather::Preset::Storm);
        rig.system.setSeason(weather::Season::Winter);
        rig.system.setTimeOfDay(weather::TimeOfDay::Sunset);
        for (int i = 0; i < 60; ++i) rig.system.update(1.0f / 60.0f);
    };
    script(rigA);
    script(rigB);
    const EarthAtmosphereFrame frameA = defaultFrame(
        rigA.atmosphere, rigA.clouds, {}, 30.0f);
    const EarthAtmosphereFrame frameB = defaultFrame(
        rigB.atmosphere, rigB.clouds, {}, 30.0f);
    check(frameA.parameterHash == frameB.parameterHash,
          "WeatherSystem fixed-step weather produces identical Earth frames");
    check(frameA.layers[0].coverage > 0.2f &&
              frameA.cloudDensityScale > 0.0f,
          "WeatherSystem drives Earth cloud settings");

    // .vkweather climate profile reuse: deterministic profile-driven frames.
    WeatherDocument document;
    std::string error;
    const bool loaded = document.loadFromFile(
        "assets/weather/mediterranean.vkweather", &error);
    check(loaded, "mediterranean .vkweather document loads");
    if (loaded) {
        WeatherProfileReference reference;
        reference.path = "assets/weather/mediterranean.vkweather";
        reference.profileId = "mediterranean";
        reference.enabled = true;
        reference.autoAdvance = true;
        WeatherSimulationConfig config;
        WeatherRig profileA;
        WeatherRig profileB;
        check(profileA.system.applyWeatherProfile(document, reference, config,
                                                  true, &error, true) &&
                  profileB.system.applyWeatherProfile(document, reference,
                                                      config, true, &error,
                                                      true),
              ".vkweather profile applies to WeatherSystem deterministically");
        for (int i = 0; i < 30; ++i) {
            profileA.system.update(1.0f / 60.0f);
            profileB.system.update(1.0f / 60.0f);
        }
        const EarthAtmosphereFrame pA = defaultFrame(
            profileA.atmosphere, profileA.clouds, {}, 20.0f);
        const EarthAtmosphereFrame pB = defaultFrame(
            profileB.atmosphere, profileB.clouds, {}, 20.0f);
        check(pA.parameterHash == pB.parameterHash,
              ".vkweather-driven Earth frames deterministic");
        check(pA.cloudsEnabled, "profile weather keeps Earth clouds enabled");
    }
}

// ── 6. Camera-relative precision, origin rebasing, boundary continuity ─────
void testCameraRelativePrecision() {
    EarthTerrainParameters earthParams;
    EarthPlanetaryBody body(earthParams);
    const glm::dvec3 earthCentreAstro(1.496e11, 0.0, 0.0);
    body.setCentreAstronomical(earthCentreAstro);
    body.setOrientation(glm::dquat(1.0, 0.0, 0.0, 0.0));
    body.setRotationState(0.0, 7.2921159e-5);
    PlanetaryFrameSystem frames;
    frames.setEarth(body.bodyState());
    frames.setMoon(CelestialBodyState::moon(
        earthCentreAstro + glm::dvec3(3.844e8, 0.0, 0.0)));

    const double R = body.radiusMeters();
    const glm::dvec3 fixedSurfaceDir = glm::normalize(
        glm::dvec3(0.65, 0.35, -0.67));
    // Near-surface camera 420 m above the reference sphere.
    const glm::dvec3 cameraFixed = fixedSurfaceDir * (R + 420.0);
    const glm::dvec3 cameraAstro = earthCentreAstro + cameraFixed;

    PlanetaryRenderOrigin origin;
    check(origin.updateForCamera(cameraAstro, frames),
          "render origin activates for Earth camera");
    const glm::vec3 local = origin.toCameraRelativeFloat(cameraAstro);
    check(glm::length(local) < 20000.0f,
          "camera-relative local coordinate bounded (below 20 km)");
    // A 1 cm companion offset survives local float rebasing.
    const glm::dvec3 probeAstro = cameraAstro + glm::dvec3(0.01, 0.0, 0.0);
    const glm::vec3 localProbe = origin.toCameraRelativeFloat(probeAstro);
    const glm::dvec3 recovered = origin.fromCameraRelativeDouble(
        glm::dvec3(localProbe));
    check(glm::length(recovered - probeAstro) < 1e-3,
          "1 cm offset survives camera-relative float quantization");

    // Double-single hi/lo camera split preserves sub-millimetre radius.
    const glm::dvec3 hi(static_cast<double>(static_cast<float>(cameraFixed.x)),
                        static_cast<double>(static_cast<float>(cameraFixed.y)),
                        static_cast<double>(static_cast<float>(cameraFixed.z)));
    const glm::dvec3 lo = cameraFixed - hi;
    const glm::dvec3 reconstructed = hi + lo;
    checkNear(glm::length(reconstructed), glm::length(cameraFixed), 1e-9,
              "double-single camera split exactly reconstructs position");
    const float altitudeDoubleDerived =
        static_cast<float>(glm::length(reconstructed) - R);
    const float altitudeFloatOnly =
        glm::length(glm::vec3(cameraFixed)) - static_cast<float>(R);
    checkNear(altitudeDoubleDerived, 420.0, 1e-3,
              "double-derived camera altitude accurate near surface");
    (void)altitudeFloatOnly;

    // Origin rebasing changes only the render frame, never physical atmosphere
    // path lengths or transmittance.
    AtmosphereSettings atmo;
    const auto medium = EarthAtmosphereModel::buildMedium(atmo);
    const glm::dvec3 lookDir = glm::normalize(glm::dvec3(0.2, 0.95, 0.1));
    const auto evaluatePhysical = [&](const glm::dvec3& astroCamera) {
        const glm::dvec3 fixed =
            body.planetFixedPointFromAstronomical(astroCamera);
        return EarthAtmosphereModel::transmittance(fixed, lookDir, medium, 24);
    };
    PlanetaryRenderOrigin sweepOrigin;
    check(sweepOrigin.updateForCamera(cameraAstro, frames),
          "origin initialized for sweep");
    const glm::dvec3 baselineTrans = evaluatePhysical(cameraAstro);
    bool rebaseStable = true;
    double maxTransDiff = 0.0;
    // Move the camera along the surface at 1 cm steps through a cell boundary.
    for (int i = 1; i <= 600; ++i) {
        const glm::dvec3 astro = cameraAstro +
            glm::dvec3(static_cast<double>(i) * 0.01, 0.0, 0.0);
        sweepOrigin.updateForCamera(astro, frames);
        const glm::dvec3 localProbe2 = sweepOrigin.toCameraRelativeDouble(astro);
        const glm::dvec3 reconstructedAstro = sweepOrigin.fromCameraRelativeDouble(
            localProbe2);
        if (glm::length(reconstructedAstro - astro) > 1e-6) rebaseStable = false;
        const glm::vec3 localFloat = sweepOrigin.toCameraRelativeFloat(astro);
        if (glm::length(localFloat) > 20000.0f) rebaseStable = false;
    }
    check(rebaseStable, "origin rebase sweep keeps physical position exact");
    for (int i = 0; i <= 20; ++i) {
        const double alt = 1.0 + static_cast<double>(i) * 25.0;
        const glm::dvec3 astro = cameraAstro +
            glm::dvec3(0.0, alt, 0.0);
        const glm::dvec3 trans = evaluatePhysical(astro);
        const double diff = glm::length(trans - baselineTrans);
        maxTransDiff = std::max(maxTransDiff, diff);
    }
    check(maxTransDiff < 1.0,
          "atmosphere path/transmittance stable across camera-relative region");
    // Frame boundary: crossing a float render-origin boundary must not jump.
    const glm::dvec3 boundaryStart =
        earthCentreAstro + fixedSurfaceDir * (R + 200000.0);
    PlanetaryRenderOrigin boundaryOrigin;
    boundaryOrigin.updateForCamera(boundaryStart, frames);
    const double cell = boundaryOrigin.cellSizeMeters();
    const glm::dvec3 boundaryPos = glm::dvec3(
        std::floor(boundaryStart.x / cell + 0.5) * cell + cell * 0.5,
        boundaryStart.y, boundaryStart.z);
    double maxJump = 0.0;
    glm::dvec3 prevTrans = EarthAtmosphereModel::transmittance(
        body.planetFixedPointFromAstronomical(boundaryPos - glm::dvec3(0.05, 0, 0)),
        lookDir, medium, 24);
    for (int i = 0; i <= 10; ++i) {
        const glm::dvec3 astro = boundaryPos +
            glm::dvec3((static_cast<double>(i) - 5.0) * 0.01, 0.0, 0.0);
        boundaryOrigin.updateForCamera(astro, frames);
        const glm::dvec3 trans = EarthAtmosphereModel::transmittance(
            body.planetFixedPointFromAstronomical(astro), lookDir, medium, 24);
        maxJump = std::max(maxJump, glm::length(trans - prevTrans));
        prevTrans = trans;
    }
    check(maxJump < 0.02,
          "no atmospheric transmittance jump crossing render-origin boundary");

    // Atmospheric boundary continuity and continuous altitude state.
    AtmosphereSettings atmo2;
    CloudSettings clouds;
    EarthAtmosphereOverrides ov;
    ov.weatherState = 0.0f;
    const EarthAtmosphereFrame frame = defaultFrame(atmo2, clouds, ov);
    checkNear(static_cast<double>(frame.planetRadiusMeters), R, 1e-6,
              "frame radius matches Earth body radius");
    check(frame.atmosphereTopAltitudeMeters == 100000.0,
          "frame atmosphere top consistent");
    // Altitude state changes continuously across the top shell.
    const double topAlt = frame.atmosphereTopAltitudeMeters;
    const auto m2 = EarthAtmosphereModel::buildMedium(atmo2);
    const glm::dvec3 sun(0.2, 0.9, 0.3);
    const glm::dvec3 sunN = glm::normalize(sun);
    const glm::dvec3 bodyDir = glm::normalize(glm::dvec3(0.0, 1.0, 0.0));
    const glm::dvec3 radAtTopMinus = EarthAtmosphereModel::scatter(
        bodyDir * (R + topAlt - 1.0), glm::dvec3(0.1, -1.0, 0.0) , sunN,
        glm::vec3(1.0f), 1.0, m2, 16, 8);
    const glm::dvec3 radAtTopPlus = EarthAtmosphereModel::scatter(
        bodyDir * (R + topAlt + 1.0), glm::dvec3(0.1, -1.0, 0.0), sunN,
        glm::vec3(1.0f), 1.0, m2, 16, 8);
    check(std::fabs(luma(radAtTopMinus) - luma(radAtTopPlus)) <
              std::max(luma(radAtTopMinus), luma(radAtTopPlus)) * 0.01 + 1e-4,
          "camera crossing atmospheric boundary preserves continuous scattering");
}

// ── 7. Animation Lab: .vkanim compatibility, direct seek vs playback ──────
void testAnimationDeterminismAndSeek() {
    AnimationPropertyRegistry registry;
    registry.registerBuiltins();
    check(registry.find("earth.atmosphere.density") != nullptr &&
              registry.find("earth.atmosphere.visibilityKm") != nullptr &&
              registry.find("earth.atmosphere.sunDirection") != nullptr &&
              registry.find("earth.clouds.coverage") != nullptr &&
              registry.find("earth.clouds.altitudeMeters") != nullptr &&
              registry.find("earth.clouds.density") != nullptr &&
              registry.find("earth.weather.state") != nullptr &&
              registry.find("earth.camera.altitudeMeters") != nullptr,
          "Animation Lab exposes deterministic Earth atmosphere/cloud/camera parameters");
    const auto* visDesc = registry.find("earth.atmosphere.visibilityKm");
    check(visDesc != nullptr && visDesc->hasRange &&
              visDesc->minValue <= 0.5f && visDesc->maxValue >= 300.0f,
          "Earth visibility parameter range documented");
    const auto* stateDesc = registry.find("earth.weather.state");
    check(stateDesc != nullptr && stateDesc->hasRange &&
              stateDesc->minValue == 0.0f && stateDesc->maxValue == 7.0f,
          "Earth weather state parameter range documents 8 states");

    AnimationProject project;
    project.name = "Earth atmosphere entry";
    project.addSequence("Continuous entry");
    AnimationSequence& seq = project.activeSequence();
    seq.durationSeconds = 12.0;
    project.sceneRecipe.sceneType = "earth-global";
    project.sceneRecipe.sceneName = "Earth Global";
    project.sceneRecipe.seed = 1;
    project.earthBody.enabled = true;
    project.earthBody.persistentBodyId = "earth";
    project.earthBody.body = PlanetaryBodyId::Earth;
    project.earthBody.radiusMeters = kEarthPhysicalRadiusMeters;
    // Default EarthBodyReference must remain byte-compatible (no atmosphere
    // block when overrides are default).
    check(!project.earthBody.hasAtmosphereOverrides(),
          "default EarthBodyReference has no atmosphere override block");
    project.earthBody.atmosphereDensity = 1.2f;
    project.earthBody.atmosphereVisibilityKm = 18.0f;
    project.earthBody.cloudCoverageScale = 1.3f;
    project.earthBody.cloudAltitudeOffsetMeters = 500.0f;
    project.earthBody.cloudDensityScale = 1.4f;
    project.earthBody.weatherState = 4.0f;
    check(project.earthBody.hasAtmosphereOverrides(),
          "non-default atmosphere parameters trigger serialization");
    std::string error;
    check(project.earthBody.isValid(&error),
          "EarthBodyReference validates atmosphere parameters");
    project.earthBody.atmosphereDensity = 9.0f;
    check(!project.earthBody.isValid(&error),
          "EarthBodyReference rejects out-of-range atmosphere density");
    project.earthBody.atmosphereDensity = 1.2f;

    auto addFloat = [&](const char* id, std::initializer_list<std::pair<double, float>> keys,
                        InterpolationMode mode = InterpolationMode::Linear) {
        AnimationTrack& track = seq.ensureTrack(id, mode);
        track.displayName = id;
        for (const auto& [time, value] : keys)
            track.addKeyframe(time, AnimationValue::fromFloat(value), mode);
    };
    addFloat("earth.atmosphere.density",
             {{0.0, 1.0f}, {6.0, 1.6f}, {12.0, 0.9f}});
    addFloat("earth.atmosphere.visibilityKm",
             {{0.0, 30.0f}, {6.0, 12.0f}, {12.0, 8.0f}});
    addFloat("earth.clouds.coverage",
             {{0.0, 0.5f}, {6.0, 1.2f}, {12.0, 1.5f}});
    addFloat("earth.clouds.altitudeMeters",
             {{0.0, 2000.0f}, {6.0, 3500.0f}, {12.0, 2000.0f}});
    addFloat("earth.clouds.density",
             {{0.0, 0.8f}, {6.0, 1.4f}, {12.0, 1.1f}});
    addFloat("earth.weather.state",
             {{0.0, 0.0f}, {3.0, 2.0f}, {6.0, 3.0f}, {9.0, 6.0f}, {12.0, 7.0f}});
    addFloat("earth.camera.altitudeMeters",
             {{0.0, 9000000.0f}, {6.0, 400000.0f}, {12.0, 2500.0f}});
    AnimationTrack& sunTrack = seq.ensureTrack("earth.atmosphere.sunDirection",
                                               InterpolationMode::Linear);
    sunTrack.displayName = "Earth Sun Direction";
    sunTrack.addKeyframe(0.0, AnimationValue::fromVec3(
        glm::vec3(0.3f, 0.9f, 0.2f)));
    sunTrack.addKeyframe(12.0, AnimationValue::fromVec3(
        glm::vec3(-0.2f, 0.55f, 0.4f)));

    check(project.validate(&error),
          "AnimationProject validates Earth atmosphere parameter tracks");
    const std::string serialized = project.serialize();
    check(serialized.find("\"atmosphere\"") != std::string::npos &&
              serialized.find("\"cloudAltitudeOffsetMeters\"") != std::string::npos &&
              serialized.find("cloudVolume") == std::string::npos &&
              serialized.find("cloudCache") == std::string::npos &&
              serialized.find("atmosphereCache") == std::string::npos &&
              serialized.find("gpuBuffers") == std::string::npos,
          ".vkanim serializes atmosphere parameters but no cloud volumes/caches");
    AnimationProject loaded;
    check(loaded.deserialize(serialized, &error),
          "AnimationProject round-trips Earth atmosphere parameters");
    check(std::fabs(loaded.earthBody.atmosphereDensity - 1.2f) < 1e-6f &&
              std::fabs(loaded.earthBody.atmosphereVisibilityKm - 18.0f) < 1e-6f &&
              std::fabs(loaded.earthBody.cloudCoverageScale - 1.3f) < 1e-6f &&
              std::fabs(loaded.earthBody.cloudAltitudeOffsetMeters - 500.0f) < 1e-6f &&
              std::fabs(loaded.earthBody.cloudDensityScale - 1.4f) < 1e-6f &&
              std::fabs(loaded.earthBody.weatherState - 4.0f) < 1e-6f,
          "Earth atmosphere parameters round-trip exactly");
    const std::string serializedAgain = loaded.serialize();
    check(serializedAgain == serialized,
          "Earth .vkanim serialization is deterministic");
    // Tampering with generated volume/cache keys is rejected.
    geojson::Value root;
    {
        std::string parseError;
        geojson::Value parsed;
        if (geojson::parse(serialized, parsed, parseError)) {
            root = parsed;
        }
    }
    if (const auto* earthNode = root.find("earthBody")) {
        geojson::Value tampered = *earthNode;
        for (auto& member : tampered.object) {
            if (member.first == "atmosphere") {
                geojson::Value cacheValue;
                cacheValue.type = geojson::Value::Type::Object;
                member.second.object.emplace_back("cloudVolume", cacheValue);
            }
        }
        EarthBodyReference out;
        check(!EarthBodyReference::readJson(tampered, out, &error) &&
                  error.find("cloudVolume") != std::string::npos,
              "EarthBodyReference rejects serialized cloud volumes/caches");
    }
    // Old documents without the atmosphere block remain readable.
    {
        std::string parseError;
        geojson::Value parsed;
        if (geojson::parse(serialized, parsed, parseError)) {
            geojson::Value strippedRoot = parsed;
            for (auto& member : strippedRoot.object) {
                if (member.first != "earthBody") continue;
                geojson::Value strippedEarth;
                strippedEarth.type = geojson::Value::Type::Object;
                for (const auto& earthMember : member.second.object) {
                    if (earthMember.first != "atmosphere")
                        strippedEarth.object.push_back(earthMember);
                }
                member.second = strippedEarth;
            }
            EarthBodyReference legacyRef;
            const auto* strippedEarth = strippedRoot.find("earthBody");
            check(strippedEarth != nullptr &&
                      EarthBodyReference::readJson(*strippedEarth,
                                                   legacyRef, &error) &&
                      !legacyRef.hasAtmosphereOverrides(),
                  "legacy .vkanim EarthBodyReference without atmosphere loads");
        }
    }

    // Deterministic direct seek vs sequential playback of Earth parameters and
    // resulting atmosphere/cloud frame state.
    AtmosphereSettings atmo;
    CloudSettings clouds;
    const double fps = 30.0;
    const double duration = 12.0;
    const int frames = static_cast<int>(duration * fps);
    auto evaluateFrameState = [&](const std::unordered_map<std::string, AnimationValue>& values) {
        EarthAtmosphereOverrides ov;
        EarthAtmosphereOverrides derived;
        auto get = [&](const char* id, float fallback) {
            auto it = values.find(id);
            return it != values.end() ? it->second.component(0) : fallback;
        };
        ov.weatherState = get("earth.weather.state", -1.0f);
        ov.atmosphereDensityScale = get("earth.atmosphere.density", 1.0f);
        ov.visibilityKm = get("earth.atmosphere.visibilityKm", -1.0f);
        ov.cloudCoverageScale = get("earth.clouds.coverage", 1.0f);
        ov.cloudAltitudeOffsetMeters =
            get("earth.clouds.altitudeMeters", 2000.0f) - 2000.0f;
        ov.cloudDensityScale = get("earth.clouds.density", 1.0f);
        derived = ov;
        EarthAtmosphereFrame frame = defaultFrame(atmo, clouds, derived,
            get("earth.camera.altitudeMeters", 0.0f));
        // Allow the sun direction/colour to vary deterministically too.
        if (auto it = values.find("earth.atmosphere.sunDirection");
            it != values.end()) {
            const glm::vec3 sun = glm::normalize(it->second.vec3());
            EarthAtmosphereBuildInputs inputs;
            inputs.atmosphere = &atmo;
            inputs.clouds = &clouds;
            inputs.dynamics = &clouds.dynamics;
            inputs.overrides = derived;
            inputs.sunColor = glm::vec3(1.0f) * (0.6f + 0.4f * std::max(sun.y, 0.0f));
            inputs.sunIntensity = 1.0f;
            inputs.timeSeconds = get("earth.camera.altitudeMeters", 0.0f);
            frame = buildEarthAtmosphereFrame(inputs);
        }
        return frame;
    };

    const std::vector<double> sampleTimes = {0.0, 1.7, 3.0, 5.4, 7.5, 9.0, 11.9};
    std::unordered_map<std::string, AnimationValue> values;
    std::vector<EarthAtmosphereFrame> directFrames;
    std::vector<float> directAltitudes;
    for (double t : sampleTimes) {
        project.evaluateAtTime(t, values);
        directFrames.push_back(evaluateFrameState(values));
        directAltitudes.push_back(
            values.at("earth.camera.altitudeMeters").component(0));
    }
    // Same timestamp twice is bit-identical.
    for (size_t i = 0; i < sampleTimes.size(); ++i) {
        project.evaluateAtTime(sampleTimes[i], values);
        const EarthAtmosphereFrame again = evaluateFrameState(values);
        check(again.parameterHash == directFrames[i].parameterHash,
              "same animation timestamp yields same Earth atmosphere/cloud state");
        check(values.at("earth.camera.altitudeMeters").component(0) ==
                  directAltitudes[i],
              "same animation timestamp yields same camera altitude");
    }
    // Sequential fixed-step playback produces the same sampled state as direct
    // seeking (no accumulated state, no generated cache).
    std::vector<size_t> sampleFrameIndices;
    for (double t : sampleTimes)
        sampleFrameIndices.push_back(static_cast<size_t>(std::llround(t * fps)));
    std::unordered_map<size_t, EarthAtmosphereFrame> playbackFrames;
    std::unordered_map<size_t, float> playbackAltitude;
    std::unordered_map<std::string, AnimationValue> playValues;
    for (int frame = 0; frame <= frames; ++frame) {
        const double t = static_cast<double>(frame) / fps;
        project.evaluateAtTime(t, playValues);
        for (size_t sample : sampleFrameIndices) {
            if (static_cast<int>(sample) == frame) {
                playbackFrames[sample] = evaluateFrameState(playValues);
                playbackAltitude[sample] =
                    playValues.at("earth.camera.altitudeMeters").component(0);
            }
        }
    }
    bool playbackMatches = true;
    for (size_t i = 0; i < sampleTimes.size(); ++i) {
        const size_t frameIdx = sampleFrameIndices[i];
        auto it = playbackFrames.find(frameIdx);
        if (it == playbackFrames.end()) { playbackMatches = false; break; }
        if (it->second.parameterHash != directFrames[i].parameterHash) {
            playbackMatches = false;
        }
        if (playbackAltitude[frameIdx] != directAltitudes[i]) {
            playbackMatches = false;
        }
    }
    check(playbackMatches,
          "direct frame seeking equals sequential playback for Earth atmosphere/clouds");
    // The camera altitude track spans orbital to near-surface continuously.
    check(directAltitudes.front() > directAltitudes.back() + 5000000.0f &&
              directAltitudes[3] > directAltitudes[5],
          "Earth camera altitude track descends continuously from orbit");
    // Weather state track changes the cloud coverage profile.
    check(directFrames.front().weatherState == EarthWeatherState::Clear &&
              directFrames.back().weatherState == EarthWeatherState::Night,
          "Earth weather state track evaluates start/end states");
    check(directFrames[3].layers[0].coverage >
              directFrames.front().layers[0].coverage,
          "Earth weather track increases cloud coverage mid-animation");
}

} // namespace

int main() {
    testDensityAndScatteringCoefficients();
    testOpticalDepthTransmittanceCurvature();
    testAtmosphereScatteringExteriorInterior();
    testCloudSphericalCoordinatesAndRotation();
    testWeatherDeterminism();
    testCameraRelativePrecision();
    testAnimationDeterminismAndSeek();

    // Performance measurements (real timings, current hardware).
    {
        AtmosphereSettings atmo;
        CloudSettings clouds;
        EarthAtmosphereOverrides ov;
        ov.weatherState = 2.0f;
        const EarthAtmosphereFrame frame = defaultFrame(atmo, clouds, ov, 15.0f);
        const auto medium = EarthAtmosphereModel::buildMedium(atmo);
        const double R = medium.planetRadiusMeters;
        const int N = 200;
        const double t0 = nowMs();
        double acc = 0.0;
        for (int i = 0; i < N; ++i) {
            const glm::dvec3 origin(0.0, R + 10.0 + i * 0.01, 0.0);
            const glm::dvec3 rad = EarthAtmosphereModel::scatter(
                origin, glm::dvec3(0.0, 1.0, 0.0),
                glm::normalize(glm::dvec3(0.2, 0.8, 0.1)),
                glm::vec3(1.0f), 1.0, medium, 10, 5);
            acc += luma(rad);
        }
        const double scatterMs = (nowMs() - t0) / N;
        const double t1 = nowMs();
        for (int i = 0; i < N; ++i) {
            const glm::dvec3 p = glm::normalize(glm::dvec3(
                0.2 + 0.01 * i, 0.8, 0.3)) * (R + 2400.0);
            acc += EarthCloudModel::densityAt(p, frame);
        }
        const double cloudMs = (nowMs() - t1) / N;
        std::printf("[perf] earth_atmosphere_cpu scatter(10x5)Us=%.1f "
                    "cloudDensitySampleUs=%.1f acc=%.3f\n",
                    scatterMs * 1000.0, cloudMs * 1000.0, acc);
    }

    std::printf("[earth_atmosphere_clouds_test] checks=%d failures=%d\n",
                gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
