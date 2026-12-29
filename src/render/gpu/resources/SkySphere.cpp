#include "src/render/gpu/resources/SkySphere.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/world/weather/AtmosphericSdfSettings.hpp"
#include "src/world/weather/DustSettings.hpp"
#include "src/world/weather/PrecipitationSettings.hpp"
#include "src/world/weather/LightningRuntime.hpp"
#include "src/world/weather/SnowSettings.hpp"
#include "src/world/weather/SkySettings.hpp"
#include "src/world/weather/AuroraSettings.hpp"
#include "src/world/weather/CloudSettings.hpp"
#include "src/world/weather/AtmosphereSettings.hpp"
#include "src/world/weather/AtmosphereFogMap.hpp"
#include "src/world/weather/AtmosphereQualityProfile.hpp"
#include "src/render/gpu/ubo/SkyUniform.hpp"
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>

SkySphere::SkySphere() {}

SkySphere::~SkySphere() { cleanup(); }

void SkySphere::init(VulkanApp* app, SkySettings& settings,
                     VkDescriptorSet descriptorSet) {
    skySettings = &settings;
    VkDeviceSize sbSize = sizeof(SkyUniform);
    const bool hadBuffers = skyBuffers[0].buffer != VK_NULL_HANDLE;
    if (!hadBuffers) {
        // Descriptor-buffer sources need a device address for vkGetDescriptorEXT.
        VkBufferUsageFlags skyUsage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
        if (app->useDescriptorBuffer())
            skyUsage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        for (Buffer& buffer : skyBuffers) {
            buffer = app->createBuffer(
                sbSize, skyUsage,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                    VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        }
        skyBufferSize = sbSize;
    }
    if (app && skyBuffers[0].buffer != VK_NULL_HANDLE &&
        skyBuffers[0].mappedData != nullptr) {
        SkyUniform data{};
        fillSkyUniform(data);
        const float w = static_cast<float>(std::max(app->getWidth(), 1));
        const float h = static_cast<float>(std::max(app->getHeight(), 1));
        data.invScreenSize = glm::vec2(1.0f / w, 1.0f / h);
        data.auroraFrame = static_cast<float>(app->getCurrentFrame() % 3u);
        for (Buffer& buffer : skyBuffers) {
            if (buffer.mappedData)
                memcpy(buffer.mappedData, &data, static_cast<size_t>(sbSize));
        }
    }
    if (descriptorSet != VK_NULL_HANDLE)
        writeDescriptorSet(app, descriptorSet);
}

void SkySphere::fillSkyUniform(SkyUniform& out) const {
    // Value-initialize (not memset): the struct holds GLM types whose
    // default member initializers are the canonical zero baseline.
    out = SkyUniform{};
    if (skySettings) {
        out.horizonColor = skySettings->horizonColor;
        out.zenithColor = skySettings->zenithColor;
        out.warmth = skySettings->warmth;
        out.exponent = skySettings->exponent;
        out.sunFlare = skySettings->sunFlare;
        out.skyMode = static_cast<uint32_t>(skySettings->mode);
        out.nightHorizonColor = skySettings->night.horizon;
        out.nightZenithColor = skySettings->night.zenith;
        out.nightIntensity = skySettings->night.intensity;
        out.starIntensity = skySettings->stars.intensity;

        // ── Celestial sphere: star photo + moon ──
        out.starMapEnabled = (skySettings->stars.mapEnabled && starMapAvailable_) ? 1u : 0u;
        out.starMapIntensity = std::max(skySettings->stars.mapIntensity, 0.0f);
        out.starMapTilt = glm::radians(skySettings->stars.mapTiltDeg);
        out.starMapYaw = glm::radians(skySettings->stars.mapYawDeg);

        // Derived lunar geometry/illusion/phase/Moonlight. MyApp supplies the
        // per-frame MoonRuntime (active sun + atmosphere); before the first
        // update, compute a geometry-only fallback with the default night sun.
        const MoonSettings moon = weather::sanitizeMoon(skySettings->moon);
        weather::MoonRuntime moonRuntime = moonRuntime_;
        if (!moonRuntimeValid_) {
            AtmosphereSettings fallbackAtmosphere;
            moonRuntime = weather::computeMoonRuntime(
                moon, glm::vec3(0.0f, -1.0f, 0.0f),
                atmosphereSettings ? *atmosphereSettings : fallbackAtmosphere);
        }
        out.moonDirection = moonRuntime.physicalDirection;
        out.moonAngularRadius = moonRuntime.physicalAngularRadiusRad;
        out.moonTint = moon.tint;
        out.moonBrightness = moon.brightness;
        out.moonEarthshine = moon.earthshine;
        out.moonEnabled = moon.enabled ? 1u : 0u;
        out.moonTexturesEnabled = moonTexturesAvailable_ ? 1u : 0u;
        out.moonApparentDirection = moonRuntime.apparentDirection;
        out.moonApparentMagnification = moonRuntime.apparentMagnification;
        out.moonIllusionParams = glm::vec4(
            moon.illusionEnabled ? 1.0f : 0.0f,
            moon.illusionMaxMagnification,
            moon.illusionHorizonInfluence,
            moon.illusionCurve);
        out.moonAtmosphereParams = glm::vec4(
            moon.atmosphericRefraction ? 1.0f : 0.0f,
            moonRuntime.refractionOffsetRad,
            moonRuntime.verticalCompression,
            moonRuntime.haze01);
        out.moonHaloParams = glm::vec4(
            moonRuntime.haloEnabled ? 1.0f : 0.0f,
            moonRuntime.haloIntensity,
            moonRuntime.haloRadiusRad,
            moonRuntime.elevationDeg);
        out.moonLightColor = glm::vec4(
            moonRuntime.moonlightColor,
            moonRuntime.moonlightEnabled ? 1.0f : 0.0f);
        out.moonPhaseParams = glm::vec4(
            moonRuntime.illuminatedFraction,
            moonRuntime.phaseAngleRad,
            moonRuntime.phaseFactor,
            moonRuntime.moonlightIntensity);
        out.moonShadowParams = glm::vec4(
            moonRuntime.castShadows ? 1.0f : 0.0f,
            moonRuntime.shadowSoftness,
            moonRuntime.physicalAngularDiameterDeg,
            moonRuntime.apparentAngularDiameterDeg);
        out.moonTransmittance = glm::vec4(
            moonRuntime.atmosphericTransmittance,
            (atmosphereSettings && atmosphereSettings->enabled) ? 1.0f : 0.0f);
    }
    // Clouds share the same UBO. When no CloudSettings are attached the
    // toggles stay zero (= disabled), keeping old sky-only behavior.
    const AtmosphereQuality activeQuality =
        atmosphereSettings ? atmosphereSettings->quality : AtmosphereQuality::Medium;
    const AtmosphereQualityProfile qualityProfile =
        AtmosphereQualityProfile::forQuality(activeQuality);
    float precipCoverage = 1.0f;
    float precipDarkness = 0.0f;
    if (precipitationSettings) {
        precipCoverage = std::clamp(precipitationSettings->cloudCoverage, 0.0f, 2.5f);
        precipDarkness = std::clamp(precipitationSettings->cloudDarkness, 0.0f, 1.0f);
    }
    bool masterOn = false;
    if (cloudSettings) {
        masterOn = cloudSettings->enabled;
        if (hasCloudsOverride) masterOn = masterOn && cloudsEnabledOverride;
        out.cloudsEnabled = masterOn ? 1u : 0u;
        out.lowEnabled = cloudSettings->lowEnabled ? 1u : 0u;
        out.midEnabled = cloudSettings->midEnabled ? 1u : 0u;
        out.highEnabled = cloudSettings->highEnabled ? 1u : 0u;
        out.densityScale = cloudSettings->densityScale;
        out.windResponse = cloudSettings->windResponse;
        // Shared-wind clock: real seconds, the same clock vegetation and fire
        // sample the field with (MyApp passes mainTime to setCloudTime).
        // cloudTime (packed below) stays scaled by timeScale and only paces
        // the cloud domain's drift/warp.
        out.windTime = cloudTime;
        out.detailStrength = cloudSettings->detailStrength;
        out.cloudTime = cloudTime * std::max(cloudSettings->timeScale, 0.0f);
        out.shadowStrength = cloudSettings->shadowStrength;
        // AtmosphereQuality scales the per-sky cloud raymarch and light march.
        const int scaledSteps = static_cast<int>(std::lround(
            static_cast<float>(std::clamp(cloudSettings->raymarchSteps, 4, 24)) *
            qualityProfile.cloudRaymarchScale));
        out.raymarchSteps = static_cast<float>(
            std::clamp(scaledSteps, 4, 24));
        out.lightSteps = static_cast<float>(
            std::clamp(cloudSettings->lightSteps, 1,
                       std::max(qualityProfile.cloudLightSteps, 1)));
        // Precipitation condition controls authored for storms/rain: scale
        // cloud coverage and darken the cloud tint. Clear/no-rain defaults are
        // 1.0 / 0.0, preserving the legacy look.
        out.lowCoverage = std::clamp(cloudSettings->lowCoverage * precipCoverage,
                                     0.0f, 1.0f);
        out.lowDensity = cloudSettings->lowDensity;
        out.lowScale = cloudSettings->lowScale;
        out.lowWindSpeedMul = cloudSettings->lowWindSpeedMul;
        out.lowBaseHeight = cloudSettings->lowBaseHeight;
        out.lowThickness = cloudSettings->lowThickness;
        out.midCoverage = std::clamp(cloudSettings->midCoverage * precipCoverage,
                                     0.0f, 1.0f);
        out.midDensity = cloudSettings->midDensity;
        out.midScale = cloudSettings->midScale;
        out.midWindSpeedMul = cloudSettings->midWindSpeedMul;
        out.midBaseHeight = cloudSettings->midBaseHeight;
        out.midThickness = cloudSettings->midThickness;
        out.highCoverage = std::clamp(cloudSettings->highCoverage * precipCoverage,
                                      0.0f, 1.0f);
        out.highDensity = cloudSettings->highDensity;
        out.highScale = cloudSettings->highScale;
        out.highWindSpeedMul = cloudSettings->highWindSpeedMul;
        out.highBaseHeight = cloudSettings->highBaseHeight;
        out.highThickness = cloudSettings->highThickness;
        out.silverLining = cloudSettings->silverLining;
        out.ambientBoost = cloudSettings->ambientBoost;
        out.sunForwardG = cloudSettings->sunForwardG;
        out.exposure = cloudSettings->exposure;
        out.cloudTint = glm::max(cloudSettings->cloudTint, glm::vec3(0.0f)) *
                        (1.0f - 0.45f * precipDarkness);
        out.timeScale = cloudSettings->timeScale;
        auto packMorphology = [](CloudMorphologySettings morphology,
                                 glm::vec4& packed, glm::vec4& detail) {
            morphology.sanitize();
            packed = glm::vec4(
                static_cast<float>(static_cast<int>(morphology.profile)),
                morphology.formationScale, morphology.verticalDevelopment,
                morphology.lobeScale);
            detail = glm::vec4(morphology.structuralComplexity,
                               morphology.anvilDevelopment,
                               morphology.edgeErosion,
                               morphology.internalDensityVariation);
        };
        packMorphology(cloudSettings->lowMorphology, out.lowMorphology,
                       out.lowMorphologyDetail);
        packMorphology(cloudSettings->midMorphology, out.midMorphology,
                       out.midMorphologyDetail);
        packMorphology(cloudSettings->highMorphology, out.highMorphology,
                       out.highMorphologyDetail);
        out.cloudLightingA = glm::vec4(
            std::clamp(cloudSettings->directLightIntensity, 0.0f, 3.0f),
            std::clamp(cloudSettings->multipleScattering, 0.0f, 1.0f),
            std::clamp(cloudSettings->internalLightAttenuation, 0.0f, 2.5f),
            std::clamp(cloudSettings->densityLightingResponse, 0.0f, 1.0f));
        out.cloudLightingB = glm::vec4(
            std::clamp(cloudSettings->ambientSkyContribution, 0.0f, 2.0f),
            std::clamp(cloudSettings->moonlightContribution, 0.0f, 2.0f),
            std::clamp(cloudSettings->lightningIllumination, 0.0f, 3.0f),
            0.0f);
        CloudDynamicsSettings dyn = cloudSettings->dynamics;
        dyn.sanitize();
        out.cloudDynamicsA = glm::vec4(dyn.enabled ? 1.0f : 0.0f, dyn.time,
                                       dyn.humidity, dyn.temperatureC);
        out.cloudDynamicsB = glm::vec4(dyn.pressureHpa, dyn.stability,
                                       dyn.verticalMotion, dyn.convection);
        out.cloudDynamicsC = glm::vec4(dyn.cloudDevelopment,
                                       dyn.precipitationPotential,
                                       dyn.stormIntensity, dyn.windShear);
        out.cloudDynamicsD = glm::vec4(dyn.frontDirX, dyn.frontDirZ,
                                       dyn.frontPositionKm, dyn.frontWidthKm);
        out.cloudDynamicsE = glm::vec4(dyn.frontStrength, dyn.stormCenterXKm,
                                       dyn.stormCenterZKm, dyn.stormRadiusKm);
        out.cloudDynamicsF = glm::vec4(dyn.windX, dyn.windZ, dyn.cloudWater,
                                       dyn.visibilityKm);
        // Reserved atmosphereOptics.z/w carry the aggregated surface wetness
        // and evaporation potential (Phase 6) without growing the predecessor
        // tail; they are consumed by Atmosphere.glsl mist coupling.
        out.atmosphereOptics.z = dyn.surfaceWetness;
        out.atmosphereOptics.w = dyn.evaporationPotential;
        out.cloudLodA = glm::vec4(
            std::clamp(cloudSettings->lodFeaturePixels, 0.25f, 12.0f),
            std::clamp(cloudSettings->lodTransitionWidth, 0.1f, 1.8f),
            std::clamp(cloudSettings->lodCloseDetail, 0.05f, 1.0f),
            std::clamp(cloudSettings->lodMediumDetail, 0.05f, 1.0f));
        out.cloudLodB = glm::vec4(
            std::clamp(cloudSettings->lodDistantQuality, 0.0f, 1.0f),
            std::clamp(cloudSettings->shadowDetail, 0.0f, 1.0f),
            0.0f, 0.0f);
        out.cloudShadowParams = glm::vec4(
            std::clamp(cloudSettings->cloudShadowOpticalDepth, 0.0f, 2.0f),
            std::clamp(cloudSettings->cloudShadowOverlapFloor, 0.0f, 0.5f),
            0.0f, 0.0f);
    } else {
        out.cloudsEnabled = 0u;
    }
    // Cloud ray-cast quality (block size) + the screen mapping used to
    // reconstruct the block-center ray; independent of cloud enable so a
    // stale UBO can never produce a zero/NaN inverse size.
    out.cloudRaycastPixelSize = static_cast<float>(raycastPixelSize_);    // Accumulated wind drift (world metres): the cloud shader converts it to
    // domain units per tier and applies the cloud wind response/time scale.
    out.cloudWindDrift = cloudWindDrift;

    // ── Atmosphere (same block, appended fields) ──
    // Disabled by default: every atmosphere entry point early-outs and the
    // post composite is a straight copy, so the baseline renderer is bit-
    // identical when no AtmosphereSettings are attached.
    out.atmosphereEnabled = 0u;
    out.atmosphereQuality = 0u;
    out.fogDensity = 0.0f;
    out.fogDistanceDensity = 0.0f;
    out.fogHeightFalloff = 0.0f;
    out.fogReferenceAltitude = 0.0f;
    out.fogColor = glm::vec3(0.0f);
    out.fogNoiseStrength = 0.0f;
    out.scatterRayleigh = glm::vec3(0.0f);
    out.scatterMie = glm::vec3(0.0f);
    out.scatterMieG = 0.0f;
    out.scatterStrength = 0.0f;
    out.atmosphereHeight = 1.0f;
    out.sunScatterIntensity = 0.0f;
    out.sunScatterAmbient = 0.0f;
    out.fogMaxDistance = 1.0f;
    out.volumetricShadowSteps = 0.0f;
    out.cloudShadowSoftness = 0.0f;
    out.atmosphereModel = glm::vec4(0.0f);
    out.atmosphereLighting = glm::vec4(0.0f);
    out.atmosphereQualityParams = glm::vec4(0.0f);
    out.atmosphereFog = glm::vec4(0.0f);
    out.atmosphereFogMap = glm::vec4(0.0f);
    out.atmosphereFogMapRect = glm::vec4(0.0f);
    out.precipitationParams = glm::vec4(0.0f);
    out.atmospherePlanet = glm::vec4(0.0f, 6360000.0f, 100000.0f, 1.0f);
    out.atmosphereOptics = glm::vec4(1.0f, 25.0f, 0.0f, 0.0f);
    out.cloudLodA = glm::vec4(2.0f, 0.6f, 1.0f, 1.0f);
    out.cloudLodB = glm::vec4(0.85f, 0.8f, 0.0f, 0.0f);
    out.cloudShadowParams = glm::vec4(1.0f, 0.10f, 0.0f, 0.0f);
    // Atmospheric SDF block defaults to all-zero (disabled) when no
    // AtmosphereSettings are attached.
    out.atmSdfMode = glm::vec4(0.0f);
    out.atmSdfLayout = glm::vec4(0.0f);
    out.atmSdfMaterial = glm::vec4(0.0f);
    out.atmSdfColor = glm::vec4(0.0f);
    out.atmSdfScale = glm::vec4(0.0f);
    out.atmSdfRotation = glm::vec4(0.0f);
    out.atmSdfPrimitive0 = glm::vec4(0.0f);
    out.atmSdfPrimitive1 = glm::vec4(0.0f);
    out.atmSdfExtras = glm::vec4(0.0f);
    out.atmSdfMotion = glm::vec4(0.0f);
    out.atmSdfMask = glm::vec4(0.0f);
    out.atmSdfMaskParams = glm::vec4(0.0f);
    if (atmosphereSettings) {
        out.atmosphereEnabled = atmosphereSettings->enabled ? 1u : 0u;
        out.atmosphereQuality = static_cast<uint32_t>(atmosphereSettings->quality);
        out.fogDensity = std::max(atmosphereSettings->density, 0.0f);
        out.fogDistanceDensity = std::max(atmosphereSettings->distanceDensity, 0.0f);
        out.fogHeightFalloff = std::max(atmosphereSettings->heightFalloff, 0.0f);
        out.fogReferenceAltitude = atmosphereSettings->referenceAltitude;
        out.fogColor = atmosphereSettings->color;
        out.fogNoiseStrength = std::max(atmosphereSettings->noiseStrength, 0.0f);
        const float ss = std::max(atmosphereSettings->scatteringScale, 0.0f);
        out.scatterRayleigh = glm::max(atmosphereSettings->rayleigh, glm::vec3(0.0f)) * ss;
        const float aerosol = std::clamp(atmosphereSettings->aerosolDensity, 0.0f, 4.0f);
        out.scatterMie = glm::max(atmosphereSettings->mie, glm::vec3(0.0f)) * ss * aerosol;
        out.atmospherePlanet = glm::vec4(
            atmosphereSettings->scaleMode == AtmosphereScaleMode::PlanetScale ? 1.0f : 0.0f,
            std::clamp(atmosphereSettings->planetRadiusKm, 100.0f, 30000.0f) * 1000.0f,
            std::clamp(atmosphereSettings->atmosphereThicknessKm, 5.0f, 500.0f) * 1000.0f,
            std::clamp(atmosphereSettings->cloudAtmosphereAttenuation, 0.0f, 1.0f));
        out.atmosphereOptics = glm::vec4(
            aerosol,
            std::clamp(atmosphereSettings->visibilityKm, 1.0f, 200.0f),
            0.0f, 0.0f);
        out.scatterMieG = atmosphereSettings->mieAnisotropy;
        out.atmosphereHeight = std::max(atmosphereSettings->atmosphereHeight, 1.0f);
        out.scatterStrength = std::max(atmosphereSettings->scatteringStrength, 0.0f);
        out.sunScatterIntensity = std::max(atmosphereSettings->sunScattering, 0.0f);
        out.sunScatterAmbient = std::max(atmosphereSettings->ambientTinting, 0.0f);
        out.fogMaxDistance = std::max(atmosphereSettings->maxDistance, 1.0f);
        // Soil-level cloud shadow intensity is CloudSettings::shadowStrength;
        // the atmosphere reads the SAME transmittance (cloudSunTransmittance),
        // so ground and air can never disagree about where a cloud is.
        // Zero taps disable the atmospheric-ray quadrature entirely while
        // leaving the analytic fog/scattering in place (the shader returns
        // unit transmittance for a zero step count).
        const int tierSteps = qualityProfile.volumetricShadowSteps;
        const int userSteps = atmosphereSettings->volumetricSteps > 0
                                  ? std::clamp(atmosphereSettings->volumetricSteps, 1, 8)
                                  : 0;
        const int steps = !atmosphereSettings->raysEnabled
                              ? 0
                              : std::clamp(std::max(tierSteps, userSteps), 1, 8);
        out.volumetricShadowSteps = static_cast<float>(steps);
        out.cloudShadowSoftness = std::max(atmosphereSettings->cloudShadowSoftness, 0.0f);

        out.atmosphereModel = glm::vec4(
            atmosphereSettings->model == AtmosphereModel::PhysicalScattering ? 1.0f : 0.0f,
            std::max(atmosphereSettings->absorption, 0.0f),
            std::max(atmosphereSettings->multiScattering, 0.0f),
            std::max(atmosphereSettings->skyExposure, 0.0f));
        out.atmosphereLighting = glm::vec4(
            std::clamp(atmosphereSettings->sunAttenuation, 0.0f, 1.0f),
            std::clamp(atmosphereSettings->ambientSkyLight, 0.0f, 1.0f),
            0.0f, 0.0f);
        out.atmosphereQualityParams = glm::vec4(
            static_cast<float>(static_cast<int>(atmosphereSettings->quality)),
            static_cast<float>(qualityProfile.localFogSamples),
            qualityProfile.precipitationDensityScale,
            0.0f);
        const float fogScale = std::clamp(
            atmosphereSettings->density / 4.0e-5f, 0.0f, 8.0f);
        out.atmosphereFog = glm::vec4(
            std::max(atmosphereSettings->localFogDensity, 0.0f) * fogScale,
            std::max(atmosphereSettings->localFogHeight, 1.0f),
            std::max(atmosphereSettings->localFogRange, 1.0f),
            std::clamp(atmosphereSettings->localFogWindResponse, 0.0f, 4.0f));
        if (atmosphereFogMap && atmosphereFogMap->valid()) {
            out.atmosphereFogMap = glm::vec4(
                1.0f,
                atmosphereFogMap->originX(),
                atmosphereFogMap->originZ(),
                1.0f / std::max(atmosphereFogMap->sizeX(), 1.0f));
            out.atmosphereFogMapRect = glm::vec4(
                1.0f / std::max(atmosphereFogMap->sizeZ(), 1.0f),
                climateRenderSettings.enabled
                    ? std::clamp(climateRenderSettings.cloudCoverage, 0.0f, 1.0f)
                    : -1.0f,
                climateRenderSettings.enabled
                    ? climateRenderSettings.meanTemperatureC
                    : 12.0f,
                0.0f);
        }

        // ── Atmospheric SDF (independent of atmosphereSettings->enabled) ──
        // Repeated brush-style SDFs ray marched in the post-process pass
        // before the atmosphere so fog applies to them. Every value is
        // sanitised here; primitive packing matches BrushSdfRenderer.cpp.
        const AtmosphericSdfSettings& s = atmosphereSettings->atmosphericSdf;
        out.atmSdfMode = glm::vec4(
            s.enabled ? 1.0f : 0.0f,
            s.infiniteRepetition ? 1.0f : 0.0f,
            static_cast<float>(std::clamp(s.sdfType, 0, 12)),
            static_cast<float>(std::clamp(s.steps, 16, 128)));
        out.atmSdfLayout = glm::vec4(
            std::max(s.spacing, 0.01f),
            std::clamp(s.jitter, 0.0f, 0.25f),
            std::max(s.maxDistance, 1.0f),
            std::max(s.fadeStart, 0.0f));
        out.atmSdfMaterial = glm::vec4(
            std::max(s.fadeEnd, s.fadeStart + 0.01f),
            std::clamp(s.opacity, 0.0f, 1.0f),
            std::max(s.emission, 0.0f),
            std::clamp(s.roughness, 0.0f, 1.0f));
        out.atmSdfColor = glm::vec4(
            glm::max(s.color, glm::vec3(0.0f)),
            std::max(s.boundRadius(), 0.01f));
        out.atmSdfScale = glm::vec4(
            glm::max(s.shapeScale, glm::vec3(0.01f)),
            s.rotationSpeed);
        const glm::quat q = Transformation::getRotation(
            s.rotation.x, s.rotation.y, s.rotation.z);
        out.atmSdfRotation = glm::vec4(q.x, q.y, q.z, q.w);
        out.atmSdfPrimitive0 = glm::vec4(0.0f);
        out.atmSdfPrimitive1 = glm::vec4(0.0f);
        switch (s.sdfType) {
            case 2: // Capsule
                out.atmSdfPrimitive0 = glm::vec4(s.capsuleA, s.capsuleRadius);
                out.atmSdfPrimitive1 = glm::vec4(s.capsuleB, 0.0f);
                break;
            case 5: // Torus
                out.atmSdfPrimitive0 = glm::vec4(s.torusRadii, 0.0f, 0.0f);
                break;
            case 8: // Tapered cylinder
                out.atmSdfPrimitive0 = glm::vec4(s.taperedCylinderRadii, 0.0f, 0.0f);
                break;
            case 9: // Tapered capsule
            case 10: // SVG extrusion / GPU tapered-capsule fallback
                out.atmSdfPrimitive0 = glm::vec4(s.capsuleA, s.taperedCapsuleRadii.x);
                out.atmSdfPrimitive1 = glm::vec4(s.capsuleB, s.taperedCapsuleRadii.y);
                break;
            case 12: // Prism
                out.atmSdfPrimitive0 = glm::vec4(
                    static_cast<float>(std::clamp(s.prismSides, 3, 256)),
                    std::max(s.prismRadius, 1.0e-4f),
                    std::max(s.prismHalfDepth, 1.0e-4f),
                    0.0f);
                break;
            default:
                break;
        }
        // x seed, y positioning mode (0 Fibonacci, 1 blue noise, 2 Perlin FBM),
        // z cell-space FBM frequency, w FBM octaves.
        out.atmSdfExtras = glm::vec4(
            static_cast<float>(s.seed),
            static_cast<float>(std::clamp(s.positionMode, 0, 2)),
            std::clamp(s.fbmFrequency, 0.01f, 8.0f),
            static_cast<float>(std::clamp(s.fbmOctaves, 1, 8)));
        // x wind-driven positions, y organic per-cell rotation,
        // z surfaceMode (0 solid, 1 water), w brush/material index.
        out.atmSdfMotion = glm::vec4(
            s.windDrivenPositions ? 1.0f : 0.0f,
            s.organicRotation ? 1.0f : 0.0f,
            static_cast<float>(std::clamp(
                static_cast<int>(s.surfaceMode), 0, 1)),
            static_cast<float>(std::clamp(s.brushIndex, 0, 255)));
        // x maskMode (0 disabled, 1 Perlin FBM, 2 ridged Perlin),
        // y maskFrequency (cell units), z maskOctaves, w maskThreshold.
        out.atmSdfMask = glm::vec4(
            static_cast<float>(std::clamp(
                static_cast<int>(s.maskMode), 0, 2)),
            std::clamp(s.maskFrequency, 0.001f, 4.0f),
            static_cast<float>(std::clamp(s.maskOctaves, 1, 8)),
            std::clamp(s.maskThreshold, 0.0f, 1.0f));
        // x maskMinScale, yzw reserved 0.
        out.atmSdfMaskParams = glm::vec4(
            std::clamp(s.maskMinScale, 0.05f, 1.0f), 0.0f, 0.0f, 0.0f);
    }

    // ── Dynamic ground snow (src/world/weather/SnowSettings) ──
    // Defaults are zero/disabled so a scene without a weather system keeps the
    // exact pre-snow shading.
    out.snowEnabled = 0u;
    if (snowSettings) {
        out.snowEnabled = (snowSettings->enabled && snowSettings->amount > 0.0f)
                              ? 1u : 0u;
        out.snowAmount = std::max(snowSettings->amount, 0.0f);
        out.snowTemperatureC = snowSettings->temperatureC;
        out.snowLapseRateCPerKm = std::max(snowSettings->lapseRateCPerKm, 0.0f);
        out.snowMaxHeight = std::max(snowSettings->maxHeight, 0.0f);
        out.snowMeltTempC = snowSettings->meltTempC;
        out.snowFreezeTempC = snowSettings->freezeTempC;
        out.snowSlopeStart = std::clamp(snowSettings->slopeStart, 0.0f, 1.0f);
        out.snowSlopeFull = std::clamp(snowSettings->slopeFull, 0.0f, 1.0f);
        out.snowNoiseScale = std::max(snowSettings->noiseScale, 1.0e-5f);
        out.snowTemperatureJitterC = std::max(snowSettings->temperatureJitterC, 0.0f);
        out.snowReferenceAltitude = snowSettings->referenceAltitude;
        out.snowColor = glm::max(snowSettings->color, glm::vec3(0.0f));
        out.snowRoughness = std::clamp(snowSettings->roughness, 0.0f, 1.0f);
    }

    // ── Phase 8 spatial climate overlay (disabled => exact legacy values) ──
    out.climateSnow = glm::vec4(0.0f);
    out.climateAtmosphere = glm::vec4(0.0f);
    out.climateSnowMelt = glm::vec4(0.0f);
    out.climateSolar = glm::vec4(0.0f);
    if (climateRenderSettings.enabled) {
        glm::vec2 wind = climateRenderSettings.prevailingWindXZ;
        const float windLen = glm::length(wind);
        wind = windLen > 1.0e-5f ? wind / windLen : glm::vec2(0.0f, 1.0f);
        out.climateSnow = glm::vec4(
            1.0f, wind.x, wind.y,
            std::clamp(climateRenderSettings.snowAccumulationScale,
                       0.0f, 3.0f));
        // Climate owns the absolute sea/reference snow temperature so the
        // visual snowline agrees with the CPU climate field; the WeatherSystem
        // continues to supply the snow material/height/slope/noise parameters.
        out.snowTemperatureC = climateRenderSettings.snowTemperatureC;
        out.snowReferenceAltitude =
            climateRenderSettings.snowReferenceAltitudeMeters;
        out.climateAtmosphere = glm::vec4(
            std::max(climateRenderSettings.precipitationScale, 0.0f),
            std::clamp(climateRenderSettings.orographicStrength, 0.0f, 3.0f),
            std::clamp(climateRenderSettings.rainShadowStrength, 0.0f, 2.0f),
            std::clamp(climateRenderSettings.solarExposureStrength, 0.0f,
                       1.5f));
        out.climateSnowMelt = glm::vec4(
            std::clamp(climateRenderSettings.snowMeltScale, 0.0f, 4.0f),
            std::clamp(climateRenderSettings.snowlineOffsetMeters,
                       -4000.0f, 4000.0f),
            std::clamp(climateRenderSettings.ambientWetness, 0.0f, 1.0f),
            std::clamp(climateRenderSettings.relativeHumidity, 0.0f, 1.0f));
        glm::vec3 sunDir = climateRenderSettings.sunDirectionToSun;
        const float sunLen = glm::length(sunDir);
        sunDir = sunLen > 1.0e-5f ? sunDir / sunLen
                                  : glm::vec3(0.0f, 1.0f, 0.0f);
        out.climateSolar = glm::vec4(
            sunDir, std::clamp(climateRenderSettings.moistureAvailability,
                               0.0f, 1.0f));
    }

    // ── Aurora (src/world/weather/AuroraSettings) ──
    // IFS curtain parameters for shaders/includes/weather/Aurora.glsl. The
    // defaults above are zero/disabled, so a sky without aurora settings is
    // bit-identical to the pre-aurora shading. Every value is sanitised here
    // (the shader still uses defined forms for live-edited values).
    out.auroraEnabled = 0u;
    out.auroraType = 0.0f;
    if (skySettings) {
        const AuroraSettings& a = skySettings->aurora;
        out.auroraEnabled = (a.enabled && a.intensity > 0.0f) ? 1u : 0u;
        out.auroraType = static_cast<float>(std::clamp(
            static_cast<int>(a.type), 0, kAuroraTypeCount - 1));
        out.auroraColorLow = glm::max(a.colorLow, glm::vec3(0.0f));
        out.auroraColorHigh = glm::max(a.colorHigh, glm::vec3(0.0f));
        out.auroraIntensity = std::max(a.intensity, 0.0f);
        out.auroraCoverage = std::clamp(a.coverage, 0.0f, 1.0f);
        out.auroraHeight = std::clamp(a.height, 0.05f, 1.0f);
        out.auroraSpeed = std::max(a.speed, 0.0f);
        out.auroraTwist = std::clamp(a.twist, 0.0f, 4.0f);
        out.auroraIterations = static_cast<float>(std::clamp(a.iterations, 8, 48));
        out.auroraGlow = std::clamp(a.glow, 0.0f, 1.0f);
    }
    // Global sky clock (setCloudTime: real/main time, or frozen). Deliberately
    // outside the cloudSettings branch: the curtains keep their pace when the
    // clouds are absent, and the shader scales it by auroraSpeed.
    out.auroraTime = cloudTime;

    // ── Ground flying dust (src/world/weather/DustSettings) ──
    // Defaults are zero/disabled so a scene without a weather system keeps the
    // exact pre-dust post-process output. Every packed value is sanitised here.
    out.dustMode = glm::vec4(0.0f);
    out.dustShape = glm::vec4(0.0f);
    out.dustWarp = glm::vec4(0.0f);
    out.dustMaterial = glm::vec4(0.0f);
    out.dustColor = glm::vec4(0.0f);
    // Host-integrated shared-wind drift is always published so the shader sees
    // the live wind direction even when the dust layer is currently disabled.
    out.dustWind = glm::vec4(dustWindDrift, 0.0f, 0.0f);
    if (dustSettings) {
        const weather::DustSettings& d = *dustSettings;
        out.dustMode = glm::vec4(
            d.enabled ? 1.0f : 0.0f,
            static_cast<float>(std::clamp(d.steps, 8, 64)),
            std::max(d.maxDistance, 1.0f),
            d.baseHeight);
        out.dustShape = glm::vec4(
            std::max(d.height, 0.1f),
            std::clamp(d.coverage, 0.0f, 1.0f),
            std::max(d.noiseScale, 1.0e-5f),
            static_cast<float>(std::clamp(d.octaves, 1, 6)));
        out.dustWarp = glm::vec4(
            std::clamp(d.domainWarp, 0.0f, 4.0f),
            std::clamp(d.turbulence, 0.0f, 1.0f),
            std::clamp(d.windResponse, 0.0f, 4.0f),
            std::clamp(d.speed, 0.0f, 5.0f));
        out.dustMaterial = glm::vec4(
            std::max(d.density, 0.0f),
            std::max(d.brightness, 0.0f),
            0.0f, 0.0f);
        out.dustColor = glm::vec4(glm::max(d.color, glm::vec3(0.0f)), 0.0f);
    }

    // ── Thunderstorm / GPU rain / dynamic surface water (tail) ──
    out.lightningColorFlash = glm::vec4(0.0f);
    out.lightningDirectionDistance = glm::vec4(0.0f, 1.0f, 0.0f, 1000.0f);
    out.lightningParams = glm::vec4(0.0f);
    out.precipitationFx = glm::vec4(0.0f);
    out.surfaceWaterGrid = surfaceWaterGridUniform;
    out.surfaceWaterLayout = surfaceWaterLayoutUniform;
    out.surfaceWaterVisual = surfaceWaterVisualUniform;
    out.surfaceWaterWeather = surfaceWaterWeatherUniform;
    if (precipitationSettings) {
        const weather::PrecipitationSettings& p = *precipitationSettings;
        out.precipitationFx = glm::vec4(
            std::clamp(p.rainIntensity, 0.0f, 4.0f),
            std::clamp(p.particleDensity, 0.0f, 1.5f),
            std::clamp(p.rainVelocity, 0.5f, 30.0f),
            std::clamp(p.windTurbulence, 0.0f, 1.5f));
        out.precipitationParams = glm::vec4(
            std::clamp(p.dropSize, 0.2f, 4.0f),
            std::max(p.windStrength, 0.0f),
            std::clamp(p.visibilityScale, 0.05f, 1.0f),
            glm::radians(p.windDirectionDeg));
    }
    if (lightningRuntime && lightningRuntime->strike.active) {
        const weather::LightningStrike& s = lightningRuntime->strike;
        const float flash = std::clamp(s.flash, 0.0f, 4.0f);
        const float age01 = s.duration > 1.0e-4f
            ? std::clamp(s.age / s.duration, 0.0f, 1.0f) : 1.0f;
        const float seed01 = static_cast<float>(s.seed & 0xffffu) / 65535.0f;
        out.lightningColorFlash = glm::vec4(s.color, flash);
        out.lightningDirectionDistance =
            glm::vec4(glm::normalize(s.direction), std::max(s.distance, 1.0f));
        out.lightningParams = glm::vec4(
            seed01, age01, std::max(s.duration, 0.01f),
            flash > 0.001f ? 1.0f : 0.0f);
    }
}

void SkySphere::update(VulkanApp* app) {
    const uint32_t slot = app
        ? static_cast<uint32_t>(app->getCurrentFrame() % skyBuffers.size())
        : 0u;
    activeSkyBuffer_ = slot;
    Buffer& buffer = skyBuffers[slot];
    if (buffer.buffer == VK_NULL_HANDLE || buffer.mappedData == nullptr) return;
    SkyUniform skyData;
    fillSkyUniform(skyData);
    if (app) {
        const float w = static_cast<float>(std::max(app->getWidth(), 1));
        const float h = static_cast<float>(std::max(app->getHeight(), 1));
        skyData.invScreenSize = glm::vec2(1.0f / w, 1.0f / h);
        skyData.auroraFrame = static_cast<float>(slot);
    }
    memcpy(buffer.mappedData, &skyData, static_cast<size_t>(skyBufferSize));
}

void SkySphere::writeDescriptorSet(VulkanApp* app, VkDescriptorSet descriptorSet) {
    writeDescriptorSetForFrame(app, descriptorSet, activeSkyBuffer_);
}

void SkySphere::writeDescriptorSetForFrame(VulkanApp* app,
                                           VkDescriptorSet descriptorSet,
                                           uint32_t frame) {
    if (!app || descriptorSet == VK_NULL_HANDLE) return;
    const Buffer& buffer = skyBuffers[frame % skyBuffers.size()];
    if (buffer.buffer == VK_NULL_HANDLE) return;
    VkDescriptorBufferInfo skyBufInfo{ buffer.buffer, 0, skyBufferSize };
    VkWriteDescriptorSet skyWrite{};
    skyWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    skyWrite.dstSet = descriptorSet;
    skyWrite.dstBinding = 6;
    skyWrite.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    skyWrite.descriptorCount = 1;
    skyWrite.pBufferInfo = &skyBufInfo;
    app->updateDescriptorSet({ skyWrite });
}

void SkySphere::cleanup() {
    // Clear local handles. VulkanResourceManager will perform destruction.
    for (Buffer& buffer : skyBuffers) {
        buffer.buffer = VK_NULL_HANDLE;
        buffer.memory = VK_NULL_HANDLE;
    }
    activeSkyBuffer_ = 0;
}
