// Phase 9 CPU acceptance suite for the physically based atmosphere LUTs,
// atmospheric scattering stability, four-tier quality profile and the
// terrain-aware fog map built from the existing Phase 8 ClimateField.
//
// Build/run: scripts/test_atmosphere_phase9.sh

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/climate/ClimatePreset.hpp"
#include "src/world/weather/AtmosphereFogMap.hpp"
#include "src/world/weather/AtmosphereLut.hpp"
#include "src/world/weather/AtmosphereModel.hpp"
#include "src/world/weather/AtmosphereQuality.hpp"
#include "src/world/weather/AtmosphereQualityProfile.hpp"
#include "src/world/weather/AtmosphereSettings.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::cerr << "FAIL: " << what << std::endl;
    }
}

bool nearf(float a, float b, float eps = 1.0e-4f) {
    return std::fabs(a - b) <= eps;
}

bool finite3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool inRange01(const glm::vec3& v) {
    return finite3(v) && v.x >= -1.0e-5f && v.x <= 1.0f + 1.0e-5f &&
           v.y >= -1.0e-5f && v.y <= 1.0f + 1.0e-5f &&
           v.z >= -1.0e-5f && v.z <= 1.0f + 1.0e-5f;
}

float luma(const glm::vec3& c) {
    return 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z;
}

class FunctionalTerrain : public HeightFunction {
public:
    explicit FunctionalTerrain(std::function<float(float, float)> fn)
        : fn_(std::move(fn)) {}
    float getHeightAt(float x, float z) const override { return fn_(x, z); }
private:
    std::function<float(float, float)> fn_;
};

glm::vec3 dirFromAzEl(float azRad, float elRad) {
    const float ce = std::cos(elRad);
    return glm::normalize(glm::vec3(ce * std::cos(azRad), std::sin(elRad),
                                    ce * std::sin(azRad)));
}

} // namespace

int main() {
    // ── 1. Four-tier quality profile ───────────────────────────────────────
    const auto low = AtmosphereQualityProfile::forQuality(AtmosphereQuality::Low);
    const auto med = AtmosphereQualityProfile::forQuality(AtmosphereQuality::Medium);
    const auto high = AtmosphereQualityProfile::forQuality(AtmosphereQuality::High);
    const auto ultra = AtmosphereQualityProfile::forQuality(AtmosphereQuality::Ultra);
    check(static_cast<int>(AtmosphereQuality::Ultra) == 3, "Ultra tier value is 3");
    check(std::string(AtmosphereQualityProfile::name(AtmosphereQuality::Ultra)) == "Ultra",
          "Ultra tier name");
    check(low.skyLutAzimuth <= med.skyLutAzimuth &&
              med.skyLutAzimuth <= high.skyLutAzimuth &&
              high.skyLutAzimuth <= ultra.skyLutAzimuth,
          "sky LUT azimuth resolution increases with tier");
    check(low.skyIntegrationSteps <= med.skyIntegrationSteps &&
              med.skyIntegrationSteps <= high.skyIntegrationSteps &&
              high.skyIntegrationSteps <= ultra.skyIntegrationSteps,
          "sky integration steps increase with tier");
    check(low.volumetricShadowSteps == 1 && med.volumetricShadowSteps == 2 &&
              high.volumetricShadowSteps == 4 && ultra.volumetricShadowSteps == 6,
          "cloud-shadow tap budgets match tier table");
    check(low.localFogSamples == 1 && med.localFogSamples == 2 &&
              high.localFogSamples == 4 && ultra.localFogSamples == 6,
          "terrain fog tap budgets match tier table");
    check(low.cloudRaymarchScale < med.cloudRaymarchScale &&
              med.cloudRaymarchScale < high.cloudRaymarchScale &&
              high.cloudRaymarchScale < ultra.cloudRaymarchScale,
          "cloud raymarch scale increases monotonically");
    check(low.cloudLightSteps == 1 && ultra.cloudLightSteps == 4,
          "cloud light-march budget tier endpoints");
    check(low.precipitationDensityScale < ultra.precipitationDensityScale,
          "precipitation density scale increases with tier");
    check(!low.cloudShadowMidHigh && med.cloudShadowMidHigh && high.cloudShadowMidHigh,
          "Mid/High cloud shadow tier gating");
    check(!low.temporalAccumulation && !ultra.temporalAccumulation,
          "temporal accumulation explicitly disabled");

    // ── 2. LUT bake / dimensions / determinism ─────────────────────────────
    AtmosphereSettings settings;
    settings.model = AtmosphereModel::PhysicalScattering;
    settings.quality = AtmosphereQuality::Medium;
    AtmosphereLut lut;
    check(!lut.valid(), "new LUT is invalid before bake");
    lut.bake(settings, settings.quality);
    check(lut.valid(), "LUT valid after bake");
    check(lut.transmittanceWidth() == AtmosphereLut::kTransmittanceStorageWidth &&
              lut.transmittanceHeight() == AtmosphereLut::kTransmittanceStorageHeight,
          "transmittance storage dimensions fixed");
    check(lut.skyWidth() == AtmosphereLut::kSkyStorageWidth &&
              lut.skyHeight() == AtmosphereLut::kSkyStorageHeight &&
              lut.skyDepth() == AtmosphereLut::kSkyStorageDepth,
          "sky LUT storage dimensions fixed");
    check(lut.transmittanceRGBA().size() ==
              static_cast<size_t>(AtmosphereLut::kTransmittanceStorageWidth) *
                  AtmosphereLut::kTransmittanceStorageHeight * 4u,
          "transmittance RGBA size");
    check(lut.skyRGBA().size() ==
              static_cast<size_t>(AtmosphereLut::kSkyStorageWidth) *
                  AtmosphereLut::kSkyStorageHeight *
                  AtmosphereLut::kSkyStorageDepth * 4u,
          "sky LUT RGBA size");
    check(lut.memoryBytes() ==
              (lut.transmittanceRGBA().size() + lut.skyRGBA().size()) * sizeof(float),
          "LUT memory accounting");
    check(lut.memoryBytes() < 2u * 1024u * 1024u,
          "LUT memory stays compact (<2 MB)");
    check(lut.effectiveSkyWidth() == med.skyLutAzimuth &&
              lut.effectiveSkyHeight() == med.skyLutElevation &&
              lut.effectiveSkyDepth() == med.skyLutSunElevation,
          "effective sky LUT resolution follows quality profile");

    AtmosphereLut lut2;
    lut2.bake(settings, settings.quality);
    check(lut2.skyRGBA() == lut.skyRGBA() &&
              lut2.transmittanceRGBA() == lut.transmittanceRGBA(),
          "LUT bake is deterministic for identical settings");

    AtmosphereLut lutUltra;
    AtmosphereSettings ultraSettings = settings;
    ultraSettings.quality = AtmosphereQuality::Ultra;
    lutUltra.bake(ultraSettings, ultraSettings.quality);
    check(lutUltra.effectiveSkyWidth() == ultra.skyLutAzimuth &&
              lutUltra.effectiveSkyDepth() == ultra.skyLutSunElevation,
          "Ultra uses the full effective resolution");
    AtmosphereLut lutLow;
    AtmosphereSettings lowSettings = settings;
    lowSettings.quality = AtmosphereQuality::Low;
    lutLow.bake(lowSettings, lowSettings.quality);
    check(lutLow.effectiveSkyWidth() == low.skyLutAzimuth &&
              lutLow.effectiveSkyWidth() < lutUltra.effectiveSkyWidth(),
          "Low uses a smaller effective sky table than Ultra");

    // ── 3. Transmittance physics and altitude ──────────────────────────────
    const glm::vec3 tZenith = lut.sampleTransmittance(0.0f, 1.0f);
    check(inRange01(tZenith), "sea-level zenith transmittance in [0,1]");
    check(tZenith.r > tZenith.g && tZenith.g > tZenith.b,
          "Rayleigh extinction removes blue first (R > G > B transmittance)");
    const glm::vec3 tMid = lut.sampleTransmittance(1000.0f, 1.0f);
    const glm::vec3 tHigh = lut.sampleTransmittance(5000.0f, 1.0f);
    check(luma(tHigh) > luma(tMid) && luma(tMid) > luma(tZenith),
          "transmittance increases with observer altitude");
    const glm::vec3 tHorizon = lut.sampleTransmittance(0.0f, 0.05f);
    check(luma(tHorizon) < luma(tZenith),
          "grazing view has lower transmittance than zenith");
    check(tHorizon.r > tHorizon.b, "grazing sun path reddens transmittance");
    const glm::vec3 tNadir = lut.sampleTransmittance(10.0f, -1.0f);
    check(luma(tNadir) <= 1.0e-3f, "downward ray hitting the ground is opaque");
    const glm::vec3 tSpace = lut.sampleTransmittance(120000.0f, 1.0f);
    check(inRange01(tSpace) && luma(tSpace) > 0.95f,
          "above the atmosphere transmittance is ~1");

    AtmosphereSettings noAbsorption = settings;
    noAbsorption.absorption = 0.0f;
    AtmosphereLut lutNoOzone;
    lutNoOzone.bake(noAbsorption, noAbsorption.quality);
    const glm::vec3 tNoOzone = lutNoOzone.sampleTransmittance(0.0f, 1.0f);
    check(lutNoOzone.valid(), "absorption-free LUT bakes");
    // Ozone absorbs mostly green/red; its removal should increase total
    // transmittance or keep it finite and physically ordered.
    check(luma(tNoOzone) >= luma(tZenith) - 1.0e-3f,
          "ozone absorption reduces or preserves transmittance");

    // Sun transmittance lookup consistency (unit sunDir.y mapping).
    const glm::vec3 sunUp(0.0f, 1.0f, 0.0f);
    check(nearf(lut.sunTransmittance(0.0f, sunUp).g, tZenith.g, 1.0e-4f),
          "sunTransmittance zenith matches transmittance LUT");
    const glm::vec3 sunLow = glm::normalize(glm::vec3(0.8f, 0.02f, 0.6f));
    const glm::vec3 tSunLow = lut.sunTransmittance(0.0f, sunLow);
    check(tSunLow.r > tSunLow.g && tSunLow.g > tSunLow.b,
          "low sun transmittance is red-shifted");

    // ── 4. Sky-view LUT behaviour ──────────────────────────────────────────
    const glm::vec3 sunNoon = glm::normalize(glm::vec3(0.35f, 0.90f, 0.25f));
    const glm::vec3 zenithDir(0.0f, 1.0f, 0.0f);
    const glm::vec3 noonZenith = lut.sampleSky(zenithDir, sunNoon, 0.0f);
    check(finite3(noonZenith), "noon zenith sky is finite");
    check(noonZenith.b > noonZenith.r, "noon zenith sky is blue-dominant");
    std::cout << "[Probe] noon zenith sky = (" << noonZenith.r << ", "
              << noonZenith.g << ", " << noonZenith.b << ") luma="
              << luma(noonZenith) << std::endl;

    // Sun directly overhead and view toward the horizon.
    const glm::vec3 sunOverhead(0.0f, 1.0f, 0.0f);
    const glm::vec3 horizonDir = glm::normalize(glm::vec3(1.0f, 0.03f, 0.0f));
    const glm::vec3 noonHorizon = lut.sampleSky(horizonDir, sunOverhead, 0.0f);
    check(finite3(noonHorizon), "noon horizon sky is finite");
    check(luma(noonHorizon) > luma(noonZenith) * 0.4f,
          "horizon sky has substantial radiance");

    // Sunset near the horizon: horizon red/blue ratio should exceed noon's.
    const glm::vec3 sunSunset = glm::normalize(glm::vec3(0.98f, 0.035f, 0.17f));
    const glm::vec3 sunsetHorizon =
        lut.sampleSky(glm::normalize(glm::vec3(0.98f, 0.06f, 0.17f)), sunSunset, 0.0f);
    check(finite3(sunsetHorizon), "sunset horizon sky is finite");
    check(sunsetHorizon.r / std::max(sunsetHorizon.b, 1.0e-5f) >
              noonHorizon.r / std::max(noonHorizon.b, 1.0e-5f),
          "sunset horizon is redder than noon horizon");
    std::cout << "[Probe] sunset horizon = (" << sunsetHorizon.r << ", "
              << sunsetHorizon.g << ", " << sunsetHorizon.b << ")"
              << std::endl;

    // Sun-direction consistency: the low-sun horizon lobe must be brighter
    // toward the sun's azimuth than opposite it, and sun transmittance must
    // be independent of azimuth for a fixed elevation.
    const glm::vec3 lowSun = dirFromAzEl(0.55f, 0.06f);
    const glm::vec3 towardSun = lut.sampleSky(dirFromAzEl(0.55f, 0.02f), lowSun, 0.0f);
    const glm::vec3 awaySun = lut.sampleSky(dirFromAzEl(0.55f + 3.14159f, 0.02f),
                                            lowSun, 0.0f);
    check(luma(towardSun) > luma(awaySun),
          "low-sun horizon lobe is brighter toward the sun azimuth");
    const glm::vec3 sunAzA = dirFromAzEl(0.2f, 0.30f);
    const glm::vec3 sunAzB = dirFromAzEl(2.1f, 0.30f);
    check(glm::length(lut.sunTransmittance(0.0f, sunAzA) -
                      lut.sunTransmittance(0.0f, sunAzB)) < 1.0e-4f,
          "sun transmittance is azimuth-independent");

    // Night: sun well below horizon -> sky radiance near black.
    const glm::vec3 sunNight = glm::normalize(glm::vec3(0.4f, -0.85f, 0.3f));
    const glm::vec3 nightZenith = lut.sampleSky(zenithDir, sunNight, 0.0f);
    check(finite3(nightZenith), "night zenith sky finite");
    check(luma(nightZenith) < luma(noonZenith) * 0.15f,
          "night sky is much darker than noon");
    std::cout << "[Probe] night zenith luma = " << luma(nightZenith) << std::endl;

    // Rotational invariance around the vertical axis.
    const float angle = 1.234f;
    auto rotY = [angle](const glm::vec3& v) {
        return glm::vec3(std::cos(angle) * v.x + std::sin(angle) * v.z, v.y,
                         -std::sin(angle) * v.x + std::cos(angle) * v.z);
    };
    const glm::vec3 noonViewDir = glm::normalize(glm::vec3(-0.4f, 0.55f, 0.73f));
    const glm::vec3 skyA = lut.sampleSky(noonViewDir, sunNoon, 0.0f);
    const glm::vec3 skyB = lut.sampleSky(rotY(noonViewDir), rotY(sunNoon), 0.0f);
    check(glm::length(skyA - skyB) < 0.08f * std::max(luma(skyA), 0.1f),
          "sky LUT is invariant under common yaw rotation");

    // Altitude: higher observer has lower sky radiance and deeper blue ratio.
    const glm::vec3 skyHigh = lut.sampleSky(zenithDir, sunNoon, 4000.0f);
    check(luma(skyHigh) < luma(noonZenith) * 0.85f,
          "higher observer sees darker sky radiance");
    check(skyHigh.b / std::max(skyHigh.r, 1.0e-5f) >
              noonZenith.b / std::max(noonZenith.r, 1.0e-5f),
          "higher altitude sky is relatively bluer");
    check(luma(lut.sampleSky(zenithDir, sunNoon, 100000.0f)) <
              luma(lut.sampleSky(zenithDir, sunNoon, 10000.0f)),
          "extreme altitude keeps decreasing sky radiance");

    // Exposure scales LUT radiance linearly.
    AtmosphereSettings exposure2 = settings;
    exposure2.skyExposure = 2.0f;
    AtmosphereLut lutExposure;
    lutExposure.bake(exposure2, exposure2.quality);
    const glm::vec3 skyExposure2 = lutExposure.sampleSky(noonViewDir, sunNoon, 0.0f);
    check(glm::length(skyExposure2 - 2.0f * skyA) < 0.05f * std::max(luma(skyA), 0.1f),
          "skyExposure doubles LUT radiance");

    // Sweep directions and sun elevations for finite, non-negative radiance.
    bool sweepFinite = true;
    float maxValue = 0.0f;
    for (int si = 0; si <= 12; ++si) {
        const float sunEl = -0.35f + 1.25f * static_cast<float>(si) / 12.0f;
        const glm::vec3 sun = dirFromAzEl(0.7f, std::asin(std::clamp(sunEl, -0.99f, 0.99f)));
        for (int vi = 0; vi < 16; ++vi) {
            const float el = -0.1f + 1.5f * static_cast<float>(vi) / 15.0f;
            const float az = -3.14159f + 6.28318f * static_cast<float>((vi * 7 + si * 3) % 16) / 16.0f;
            const glm::vec3 v = dirFromAzEl(az, std::asin(std::clamp(el, -0.99f, 0.99f)));
            const glm::vec3 s = lut.sampleSky(v, sun, 0.0f);
            if (!finite3(s) || s.x < -1.0e-5f || s.y < -1.0e-5f || s.z < -1.0e-5f)
                sweepFinite = false;
            maxValue = std::max({maxValue, s.x, s.y, s.z});
        }
    }
    check(sweepFinite, "sky LUT sweep is finite and non-negative");
    check(std::isfinite(maxValue) && maxValue < 100.0f,
          "sky LUT radiance is bounded");
    bool transSweep = true;
    for (int a = 0; a <= 10; ++a) {
        for (int z = -10; z <= 10; ++z) {
            const glm::vec3 t = lut.sampleTransmittance(
                static_cast<float>(a) * 6000.0f,
                static_cast<float>(z) / 10.0f);
            if (!inRange01(t)) transSweep = false;
        }
    }
    check(transSweep, "transmittance LUT sweep stays in [0,1]");

    // Extreme / malformed parameters stay finite after clamping.
    AtmosphereSettings extreme = settings;
    extreme.rayleigh = glm::vec3(1.0f, 1.0f, 1.0f);
    extreme.mie = glm::vec3(1.0f);
    extreme.atmosphereHeight = 1.0f;
    extreme.absorption = 100.0f;
    extreme.mieAnisotropy = 12.0f;
    extreme.skyExposure = 10.0f;
    AtmosphereLut lutExtreme;
    lutExtreme.bake(extreme, AtmosphereQuality::Low);
    const glm::vec3 extremeSky = lutExtreme.sampleSky(noonViewDir, sunNoon, 0.0f);
    const glm::vec3 extremeT = lutExtreme.sampleTransmittance(0.0f, 0.2f);
    check(lutExtreme.valid() && finite3(extremeSky) && finite3(extremeT) &&
              inRange01(extremeT),
          "extreme scattering parameters produce finite clamped tables");
    check(finite3(lut.sampleSky(glm::vec3(0.0f), glm::vec3(0.0f), 0.0f)),
          "degenerate zero directions stay finite");

    // ── 5. Terrain-aware fog map (from Phase 8 ClimateField) ───────────────
    ClimateConfig config;
    config.enabled = true;
    config.seed = 0x9E3779B9u;
    config.resolutionMeters = 32.0f;
    applyClimatePreset(ClimatePreset::Temperate, config);
    config.sanitize();
    const BoundingBox bounds(glm::vec3(-512.0f, -256.0f, -512.0f),
                             glm::vec3(512.0f, 2048.0f, 512.0f));
    auto terrain = std::make_shared<FunctionalTerrain>([](float x, float z) {
        const float valley = 60.0f - 45.0f * std::exp(-(x * x) / (2.0f * 180.0f * 180.0f));
        return valley + 35.0f * std::sin(z * 0.008f) + 12.0f * std::cos(x * 0.015f);
    });
    const ClimateField field(terrain, bounds, 0.0f, config);
    check(field.valid(), "climate field fixture valid");
    AtmosphereFogMap fogMap;
    check(!fogMap.valid(), "fog map starts invalid");
    check(fogMap.build(field), "fog map builds from valid climate field");
    check(fogMap.valid() && fogMap.width() == AtmosphereFogMap::kDefaultResolution &&
              fogMap.height() == AtmosphereFogMap::kDefaultResolution,
          "fog map uses default square resolution");
    check(fogMap.rgba().size() ==
              static_cast<size_t>(fogMap.width()) * fogMap.height() * 4u,
          "fog map RGBA size");
    check(nearf(fogMap.originX(), bounds.getMin().x, 1.0e-3f) &&
              nearf(fogMap.originZ(), bounds.getMin().z, 1.0e-3f) &&
              nearf(fogMap.sizeX(), 1024.0f, 1.0e-2f) &&
              nearf(fogMap.sizeZ(), 1024.0f, 1.0e-2f),
          "fog map bounds match the climate field");
    bool fogRangeOk = true;
    for (int i = 0; i < 64; ++i) {
        const glm::vec4 c = fogMap.sample(-500.0f + i * 15.0f, -400.0f + i * 12.0f);
        if (!std::isfinite(c.x) || c.y < -1.0e-4f || c.y > 1.0f + 1.0e-4f ||
            c.z < -1.0e-4f || c.z > 1.0f + 1.0e-4f ||
            c.w < -1.0e-4f || c.w > 1.0f + 1.0e-4f)
            fogRangeOk = false;
    }
    check(fogRangeOk, "fog map heights finite and channels in [0,1]");

    // Sample height matches the climate field elevation at the cell centres.
    bool heightMatch = true;
    for (int i = 0; i < 20; ++i) {
        const float x = -400.0f + i * 41.0f;
        const float z = -350.0f + i * 37.0f;
        ClimateSample cs;
        check(field.sample(x, z, cs), "climate sample for fog height");
        const glm::vec4 fm = fogMap.sample(x, z);
        if (std::fabs(fm.x - cs.elevationMeters) > 55.0f)
            heightMatch = false;
    }
    check(heightMatch, "fog map terrain height matches ClimateField elevation");

    AtmosphereFogMap fogMap2;
    check(fogMap2.build(field) && fogMap2.rgba() == fogMap.rgba(),
          "fog map build is deterministic");
    check(!fogMap2.build(ClimateField()), "invalid climate field rejects fog map build");

    // Local density follows the local terrain height and exponential falloff.
    const glm::vec4 centre = fogMap.sample(0.0f, 0.0f);
    const float ground = centre.x;
    const float densityGround = fogMap.localDensityAt(glm::vec3(0.0f, ground, 0.0f), 1.0e-4f, 100.0f);
    const float densityAbove = fogMap.localDensityAt(glm::vec3(0.0f, ground + 200.0f, 0.0f), 1.0e-4f, 100.0f);
    check(densityGround >= 0.0f && densityAbove >= 0.0f,
          "local fog density non-negative");
    check(densityAbove < densityGround, "local fog density decays above terrain");
    check(densityGround > 0.0f, "local fog density positive at a humid ground cell");
    check(fogMap.localDensityAt(glm::vec3(0.0f, ground, 0.0f), 0.0f, 100.0f) == 0.0f,
          "zero fog density returns zero");
    check(fogMap.memoryBytes() == fogMap.rgba().size() * sizeof(float),
          "fog map memory accounting");
    check(fogMap.memoryBytes() < 256u * 1024u, "fog map memory stays compact");

    // Invalid map samples safely to zero.
    AtmosphereFogMap emptyMap;
    check(emptyMap.sample(0.0f, 0.0f) == glm::vec4(0.0f),
          "invalid fog map samples zero");
    check(emptyMap.localDensityAt(glm::vec3(0.0f), 1.0e-4f, 100.0f) == 0.0f,
          "invalid fog map local density is zero");

    std::cout << "\nPhase 9 atmosphere CPU tests: " << gChecks
              << " checks, " << gFailures << " failures" << std::endl;
    return gFailures == 0 ? 0 : 1;
}
