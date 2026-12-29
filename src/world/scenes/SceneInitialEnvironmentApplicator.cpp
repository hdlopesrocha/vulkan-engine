#include "src/world/scenes/SceneInitialEnvironmentApplicator.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include <glm/glm.hpp>

#include "src/world/lighting/DirectionalLight.hpp"
#include "src/world/lighting/LightCollection.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/world/weather/AtmosphereSettings.hpp"
#include "src/world/weather/CloudSettings.hpp"
#include "src/world/weather/SkySettings.hpp"
#include "src/world/weather/SnowSettings.hpp"
#include "src/world/weather/WeatherSystem.hpp"
#include "src/world/weather/DustSettings.hpp"
#include "src/world/weather/VolumetricSunlightSettings.hpp"
#include "src/world/weather/WindSettings.hpp"
#include "src/world/weather/SurfaceWaterSettings.hpp"

namespace {

bool readNumber(const geojson::Value& object, const char* key, float& out) {
    double value = 0.0;
    if (!documentJsonReadNumber(object, key, value) || !std::isfinite(value)) {
        return false;
    }
    out = static_cast<float>(value);
    return true;
}

bool readBool(const geojson::Value& object, const char* key, bool& out) {
    return documentJsonReadBool(object, key, out);
}

bool readVec3(const geojson::Value* value, glm::vec3& out) {
    if (!value || !value->isArray() || value->array.size() < 3) return false;
    float c[3] = {0.0f, 0.0f, 0.0f};
    for (int i = 0; i < 3; ++i) {
        const geojson::Value& v = value->array[static_cast<size_t>(i)];
        if (!documentJsonIsFiniteNumber(v)) return false;
        c[i] = static_cast<float>(v.number);
    }
    out = glm::vec3(c[0], c[1], c[2]);
    return true;
}

int presetIndex(const std::string& name) {
    static const char* names[] = {"Clear", "PartlyCloudy", "Overcast",
                                  "Rain", "Storm", "Fog", "Snow"};
    for (int i = 0; i < 7; ++i) {
        if (name == names[i] || (name == "Partly Cloudy" && i == 1)) return i;
    }
    return 1;
}

int seasonIndex(const std::string& name) {
    static const char* names[] = {"Spring", "Summer", "Autumn", "Winter"};
    for (int i = 0; i < 4; ++i)
        if (name == names[i]) return i;
    return 0;
}

int timeIndex(const std::string& name) {
    static const char* names[] = {"Dawn", "Morning", "Noon", "Afternoon",
                                  "Sunset", "Night"};
    for (int i = 0; i < 6; ++i)
        if (name == names[i]) return i;
    return 3;
}

void applySky(SkySettings& sky, const geojson::Value& block) {
    glm::vec3 v3;
    if (readVec3(documentJsonMember(block, "horizonColor"), v3))
        sky.horizonColor = v3;
    if (readVec3(documentJsonMember(block, "zenithColor"), v3))
        sky.zenithColor = v3;
    readNumber(block, "warmth", sky.warmth);
    readNumber(block, "exponent", sky.exponent);
    readNumber(block, "sunFlare", sky.sunFlare);
    readNumber(block, "starIntensity", sky.stars.intensity);
    readNumber(block, "milkyWayIntensity", sky.stars.mapIntensity);
    readBool(block, "starMapEnabled", sky.stars.mapEnabled);
    readNumber(block, "moonBrightness", sky.moon.brightness);
    readBool(block, "moonEnabled", sky.moon.enabled);
    readNumber(block, "auroraIntensity", sky.aurora.intensity);
    readBool(block, "auroraEnabled", sky.aurora.enabled);
}

void applyMorphology(const geojson::Value& block, const char* key,
                     CloudMorphologySettings& morphology) {
    const geojson::Value* node = documentJsonMember(block, key);
    if (!node || !node->isObject()) return;
    std::string profileText;
    if (documentJsonReadString(*node, "profile", profileText)) {
        CloudMorphologyProfile profile;
        if (cloudMorphologyProfileFromString(profileText, profile)) {
            morphology.profile = profile;
        }
    }
    readNumber(*node, "formationScale", morphology.formationScale);
    readNumber(*node, "verticalDevelopment", morphology.verticalDevelopment);
    readNumber(*node, "lobeScale", morphology.lobeScale);
    readNumber(*node, "structuralComplexity", morphology.structuralComplexity);
    readNumber(*node, "anvilDevelopment", morphology.anvilDevelopment);
    readNumber(*node, "edgeErosion", morphology.edgeErosion);
    readNumber(*node, "internalDensityVariation",
               morphology.internalDensityVariation);
    morphology.sanitize();
}

void applyClouds(CloudSettings& clouds, const geojson::Value& block) {
    readBool(block, "enabled", clouds.enabled);
    float value = 0.0f;
    if (readNumber(block, "lowCoverage", value))
        clouds.lowCoverage = std::clamp(value, 0.0f, 1.0f);
    if (readNumber(block, "midCoverage", value))
        clouds.midCoverage = std::clamp(value, 0.0f, 1.0f);
    if (readNumber(block, "highCoverage", value))
        clouds.highCoverage = std::clamp(value, 0.0f, 1.0f);
    if (readNumber(block, "coverage", value)) {
        clouds.lowCoverage = std::clamp(value, 0.0f, 1.0f);
        clouds.midCoverage = std::clamp(value * 0.8f, 0.0f, 1.0f);
        clouds.highCoverage = std::clamp(value * 0.65f, 0.0f, 1.0f);
    }
    readNumber(block, "densityScale", clouds.densityScale);
    readNumber(block, "timeScale", clouds.timeScale);
    readNumber(block, "windResponse", clouds.windResponse);
    float h = 0.0f;
    if (readNumber(block, "lowBaseHeight", h)) clouds.lowBaseHeight = std::max(h, 50.0f);
    if (readNumber(block, "lowThickness", h)) clouds.lowThickness = std::max(h, 20.0f);
    if (readNumber(block, "midBaseHeight", h)) clouds.midBaseHeight = std::max(h, 100.0f);
    if (readNumber(block, "midThickness", h)) clouds.midThickness = std::max(h, 20.0f);
    if (readNumber(block, "highBaseHeight", h)) clouds.highBaseHeight = std::max(h, 200.0f);
    if (readNumber(block, "highThickness", h)) clouds.highThickness = std::max(h, 20.0f);
    readNumber(block, "exposure", clouds.exposure);
    readNumber(block, "shadowStrength", clouds.shadowStrength);
    float steps = static_cast<float>(clouds.raymarchSteps);
    if (readNumber(block, "raymarchSteps", steps))
        clouds.raymarchSteps = std::clamp(static_cast<int>(std::lround(steps)), 4, 32);
    float lightSteps = static_cast<float>(clouds.lightSteps);
    if (readNumber(block, "lightSteps", lightSteps))
        clouds.lightSteps = std::clamp(static_cast<int>(std::lround(lightSteps)), 1, 6);
    glm::vec3 tint;
    if (readVec3(documentJsonMember(block, "cloudTint"), tint) ||
        readVec3(documentJsonMember(block, "tint"), tint))
        clouds.cloudTint = tint;
    readNumber(block, "directLightIntensity", clouds.directLightIntensity);
    readNumber(block, "multipleScattering", clouds.multipleScattering);
    readNumber(block, "internalLightAttenuation", clouds.internalLightAttenuation);
    readNumber(block, "densityLightingResponse", clouds.densityLightingResponse);
    readNumber(block, "ambientSkyContribution", clouds.ambientSkyContribution);
    readNumber(block, "moonlightContribution", clouds.moonlightContribution);
    readNumber(block, "lightningIllumination", clouds.lightningIllumination);
    clouds.directLightIntensity = std::clamp(clouds.directLightIntensity, 0.0f, 3.0f);
    clouds.multipleScattering = std::clamp(clouds.multipleScattering, 0.0f, 1.0f);
    clouds.internalLightAttenuation = std::clamp(clouds.internalLightAttenuation, 0.0f, 2.5f);
    clouds.densityLightingResponse = std::clamp(clouds.densityLightingResponse, 0.0f, 1.0f);
    clouds.ambientSkyContribution = std::clamp(clouds.ambientSkyContribution, 0.0f, 2.0f);
    clouds.moonlightContribution = std::clamp(clouds.moonlightContribution, 0.0f, 2.0f);
    clouds.lightningIllumination = std::clamp(clouds.lightningIllumination, 0.0f, 3.0f);
    readNumber(block, "lodFeaturePixels", clouds.lodFeaturePixels);
    readNumber(block, "lodTransitionWidth", clouds.lodTransitionWidth);
    readNumber(block, "lodCloseDetail", clouds.lodCloseDetail);
    readNumber(block, "lodMediumDetail", clouds.lodMediumDetail);
    readNumber(block, "lodDistantQuality", clouds.lodDistantQuality);
    readNumber(block, "shadowDetail", clouds.shadowDetail);
    clouds.lodFeaturePixels = std::clamp(clouds.lodFeaturePixels, 0.25f, 12.0f);
    clouds.lodTransitionWidth = std::clamp(clouds.lodTransitionWidth, 0.1f, 1.8f);
    clouds.lodCloseDetail = std::clamp(clouds.lodCloseDetail, 0.05f, 1.0f);
    clouds.lodMediumDetail = std::clamp(clouds.lodMediumDetail, 0.05f, 1.0f);
    clouds.lodDistantQuality = std::clamp(clouds.lodDistantQuality, 0.0f, 1.0f);
    clouds.shadowDetail = std::clamp(clouds.shadowDetail, 0.0f, 1.0f);
    readNumber(block, "cloudShadowOpticalDepth", clouds.cloudShadowOpticalDepth);
    readNumber(block, "cloudShadowOverlapFloor", clouds.cloudShadowOverlapFloor);
    clouds.cloudShadowOpticalDepth = std::clamp(clouds.cloudShadowOpticalDepth, 0.0f, 2.0f);
    clouds.cloudShadowOverlapFloor = std::clamp(clouds.cloudShadowOverlapFloor, 0.0f, 0.5f);
    applyMorphology(block, "lowMorphology", clouds.lowMorphology);
    applyMorphology(block, "midMorphology", clouds.midMorphology);
    applyMorphology(block, "highMorphology", clouds.highMorphology);
}

void applyAtmosphere(AtmosphereSettings& atmosphere,
                     const geojson::Value& block) {
    readBool(block, "enabled", atmosphere.enabled);
    readBool(block, "raysEnabled", atmosphere.raysEnabled);
    readNumber(block, "density", atmosphere.density);
    readNumber(block, "distanceDensity", atmosphere.distanceDensity);
    readNumber(block, "scatteringScale", atmosphere.scatteringScale);
    readNumber(block, "sunScattering", atmosphere.sunScattering);
    readNumber(block, "ambientTinting", atmosphere.ambientTinting);
    readNumber(block, "noiseStrength", atmosphere.noiseStrength);
    readNumber(block, "absorption", atmosphere.absorption);
    readNumber(block, "multiScattering", atmosphere.multiScattering);
    readNumber(block, "skyExposure", atmosphere.skyExposure);
    readNumber(block, "sunAttenuation", atmosphere.sunAttenuation);
    readNumber(block, "ambientSkyLight", atmosphere.ambientSkyLight);
    readNumber(block, "localFogDensity", atmosphere.localFogDensity);
    readNumber(block, "localFogHeight", atmosphere.localFogHeight);
    readNumber(block, "localFogRange", atmosphere.localFogRange);
    readNumber(block, "localFogWindResponse", atmosphere.localFogWindResponse);
    std::string scaleModeText;
    if (documentJsonReadString(block, "scaleMode", scaleModeText)) {
        AtmosphereScaleMode scaleMode;
        if (atmosphereScaleModeFromString(scaleModeText, scaleMode)) {
            atmosphere.scaleMode = scaleMode;
        }
    }
    readNumber(block, "planetRadiusKm", atmosphere.planetRadiusKm);
    readNumber(block, "atmosphereThicknessKm", atmosphere.atmosphereThicknessKm);
    readNumber(block, "aerosolDensity", atmosphere.aerosolDensity);
    readNumber(block, "visibilityKm", atmosphere.visibilityKm);
    readNumber(block, "cloudAtmosphereAttenuation",
               atmosphere.cloudAtmosphereAttenuation);
    atmosphere.planetRadiusKm = std::clamp(atmosphere.planetRadiusKm, 100.0f, 30000.0f);
    atmosphere.atmosphereThicknessKm = std::clamp(atmosphere.atmosphereThicknessKm, 5.0f, 500.0f);
    atmosphere.aerosolDensity = std::clamp(atmosphere.aerosolDensity, 0.0f, 4.0f);
    atmosphere.visibilityKm = std::clamp(atmosphere.visibilityKm, 1.0f, 200.0f);
    atmosphere.cloudAtmosphereAttenuation = std::clamp(atmosphere.cloudAtmosphereAttenuation, 0.0f, 1.0f);
    std::string model;
    if (documentJsonReadString(block, "model", model)) {
        atmosphere.model = (model == "artistic" || model == "gradient")
            ? AtmosphereModel::ArtisticGradient
            : AtmosphereModel::PhysicalScattering;
    }
    float qualityValue = static_cast<float>(static_cast<int>(atmosphere.quality));
    if (readNumber(block, "quality", qualityValue)) {
        atmosphere.quality = static_cast<AtmosphereQuality>(
            std::clamp(static_cast<int>(std::lround(qualityValue)), 0, 3));
    }
    glm::vec3 v3;
    if (readVec3(documentJsonMember(block, "color"), v3) ||
        readVec3(documentJsonMember(block, "fogColor"), v3))
        atmosphere.color = v3;
    if (const geojson::Value* fog = documentJsonMember(block, "fog");
        fog && fog->isObject()) {
        applyAtmosphere(atmosphere, *fog);
    }
}

void applyWind(weather::WindSettings& wind, const geojson::Value& block) {
    readBool(block, "enabled", wind.enabled);
    readNumber(block, "speed", wind.speed);
    float amplitude = wind.fbmAmplitude;
    if (readNumber(block, "amplitude", amplitude) ||
        readNumber(block, "fbmAmplitude", amplitude))
        wind.fbmAmplitude = std::max(0.0f, amplitude);
    readNumber(block, "strength", wind.strength);
    readNumber(block, "fbmFrequency", wind.fbmFrequency);
    readNumber(block, "fbmSeed", wind.fbmSeed);
    readNumber(block, "gustStrength", wind.gustStrength);
    readNumber(block, "turbulence", wind.turbulence);
}

void applySnow(weather::SnowSettings& snow, const geojson::Value& block) {
    readBool(block, "enabled", snow.enabled);
    readNumber(block, "amount", snow.amount);
    readNumber(block, "temperatureC", snow.temperatureC);
    readNumber(block, "maxHeight", snow.maxHeight);
    readNumber(block, "meltTempC", snow.meltTempC);
    readNumber(block, "freezeTempC", snow.freezeTempC);
    readNumber(block, "slopeStart", snow.slopeStart);
    readNumber(block, "slopeFull", snow.slopeFull);
}

void applySurfaceWater(weather::SurfaceWaterSettings& settings,
                       const geojson::Value& block) {
    readBool(block, "enabled", settings.enabled);
    readNumber(block, "cellSize", settings.cellSize);
    readNumber(block, "accumulationRate", settings.accumulationRate);
    readNumber(block, "evaporationRate", settings.evaporationRate);
    readNumber(block, "drainageRate", settings.drainageRate);
    readNumber(block, "retention", settings.retention);
    readNumber(block, "runoff", settings.runoff);
    readNumber(block, "flowResistance", settings.flowResistance);
    readNumber(block, "puddleThreshold", settings.puddleThreshold);
    readNumber(block, "puddleSensitivity", settings.puddleSensitivity);
    readNumber(block, "rippleIntensity", settings.rippleIntensity);
    readNumber(block, "rippleDamping", settings.rippleDamping);
    readNumber(block, "wetnessResponse", settings.wetnessResponse);
    readNumber(block, "wetnessDryingRate", settings.wetnessDryingRate);
    readNumber(block, "wetnessCapacity", settings.wetnessCapacity);
    readNumber(block, "maxDepth", settings.maxDepth);
    readNumber(block, "windExposure", settings.windExposure);
    float value = static_cast<float>(settings.tileCells);
    if (readNumber(block, "tileCells", value))
        settings.tileCells = static_cast<int>(std::lround(value));
    value = static_cast<float>(settings.poolTilesX);
    if (readNumber(block, "poolTilesX", value))
        settings.poolTilesX = static_cast<int>(std::lround(value));
    value = static_cast<float>(settings.poolTilesZ);
    if (readNumber(block, "poolTilesZ", value))
        settings.poolTilesZ = static_cast<int>(std::lround(value));
    weather::clampSurfaceWaterSettings(settings);
}

void applySun(lighting::DirectionalLight* sun, const geojson::Value& block) {
    if (!sun) return;
    glm::vec3 v3;
    if (readVec3(documentJsonMember(block, "color"), v3)) sun->setColor(v3);
    float value = 0.0f;
    if (readNumber(block, "intensity", value))
        sun->setIntensity(std::max(0.0f, value));
    float azimuth = 0.0f;
    float elevation = 0.0f;
    sun->getHorizonSpherical(azimuth, elevation);
    bool changed = false;
    if (readNumber(block, "azimuth", value)) {
        azimuth = value;
        changed = true;
    }
    if (readNumber(block, "azimuthDeg", value)) {
        azimuth = value;
        changed = true;
    }
    if (readNumber(block, "elevation", value)) {
        elevation = value;
        changed = true;
    }
    if (readNumber(block, "elevationDeg", value)) {
        elevation = value;
        changed = true;
    }
    if (changed) sun->setFromHorizonSpherical(azimuth, elevation);
    if (readVec3(documentJsonMember(block, "direction"), v3) &&
        glm::dot(v3, v3) > 1.0e-10f) {
        sun->setDirection(glm::normalize(v3));
    }
}

} // namespace

void SceneInitialEnvironmentApplicator::applyDust(
        const geojson::Value& block, weather::DustSettings& dust) {
    if (!block.isObject()) return;
    readBool(block, "enabled", dust.enabled);
    readNumber(block, "density", dust.density);
    readNumber(block, "coverage", dust.coverage);
    readNumber(block, "height", dust.height);
    readNumber(block, "baseHeight", dust.baseHeight);
    readNumber(block, "noiseScale", dust.noiseScale);
    float octaves = static_cast<float>(dust.octaves);
    if (readNumber(block, "octaves", octaves))
        dust.octaves = std::clamp(static_cast<int>(std::lround(octaves)), 1, 6);
    readNumber(block, "turbulence", dust.turbulence);
    readNumber(block, "domainWarp", dust.domainWarp);
    readNumber(block, "windResponse", dust.windResponse);
    readNumber(block, "speed", dust.speed);
    float steps = static_cast<float>(dust.steps);
    if (readNumber(block, "steps", steps))
        dust.steps = std::clamp(static_cast<int>(std::lround(steps)), 8, 64);
    readNumber(block, "maxDistance", dust.maxDistance);
    readNumber(block, "brightness", dust.brightness);
    glm::vec3 color;
    if (readVec3(documentJsonMember(block, "color"), color)) dust.color = color;
}

void SceneInitialEnvironmentApplicator::applyVolumetricSunlight(
        const geojson::Value& block, VolumetricSunlightSettings& settings) {
    if (!block.isObject()) return;
    readBool(block, "enabled", settings.enabled);
    readBool(block, "crepuscular", settings.crepuscular);
    readNumber(block, "intensity", settings.intensity);
    readNumber(block, "scattering", settings.scattering);
    readNumber(block, "maxDistance", settings.maxDistance);
    readNumber(block, "density", settings.density);
    readNumber(block, "resolutionScale", settings.resolutionScale);
    float samples = static_cast<float>(settings.samples);
    if (readNumber(block, "samples", samples))
        settings.samples = std::clamp(static_cast<int>(std::lround(samples)), 8, 128);
    readNumber(block, "earlyOutTransmittance", settings.earlyOutTransmittance);
    readNumber(block, "sunScattering", settings.sunScattering);
    readBool(block, "sunShadows", settings.sunShadows);
    readNumber(block, "shadowMaxDistance", settings.shadowMaxDistance);
    readNumber(block, "shadowSoftness", settings.shadowSoftness);
    float shadowSteps = static_cast<float>(settings.shadowSteps);
    if (readNumber(block, "shadowSteps", shadowSteps))
        settings.shadowSteps = std::clamp(static_cast<int>(std::lround(shadowSteps)), 1, 64);
    readNumber(block, "shadowCellSize", settings.shadowCellSize);
    readNumber(block, "shaftIntensity", settings.shaftIntensity);
    readNumber(block, "shaftContrast", settings.shaftContrast);
    readNumber(block, "shaftAnisotropy", settings.shaftAnisotropy);
    readNumber(block, "rayleigh", settings.rayleigh);
    readNumber(block, "mie", settings.mie);
    readNumber(block, "mieAnisotropy", settings.mieAnisotropy);
    readNumber(block, "forwardScattering", settings.forwardScattering);
    readNumber(block, "backwardScattering", settings.backwardScattering);
    glm::vec3 color;
    if (readVec3(documentJsonMember(block, "color"), color)) settings.color = color;
    readNumber(block, "homogeneousFog", settings.homogeneousFog);
    readNumber(block, "scaleHeight", settings.scaleHeight);
    readNumber(block, "referenceAltitude", settings.referenceAltitude);
    readNumber(block, "localDensity", settings.localDensity);
    readNumber(block, "localRange", settings.localRange);
    readBool(block, "cloudShadows", settings.cloudShadows);
    readNumber(block, "cloudShadowStrength", settings.cloudShadowStrength);
    readBool(block, "temporalEnabled", settings.temporalEnabled);
    readNumber(block, "temporalHistory", settings.temporalHistory);
    readNumber(block, "depthRejection", settings.depthRejection);
    sanitizeVolumetricSunlightSettings(settings);
}

void SceneInitialEnvironmentApplicator::apply(
    const geojson::Value& block, SkySettings& sky, CloudSettings& clouds,
    AtmosphereSettings& atmosphere, weather::WindSettings& wind,
    lighting::LightCollection& lights, weather::WeatherSystem& weatherSystem,
    VolumetricSunlightSettings* volumetricSunlight) {
    if (!block.isObject()) return;

    if (const geojson::Value* weather = documentJsonMember(block, "weather");
        weather && weather->isObject()) {
        bool enabled = true;
        if (readBool(*weather, "enabled", enabled))
            weatherSystem.setEnabled(enabled);
        std::string name;
        if (documentJsonReadString(*weather, "season", name))
            weatherSystem.setSeason(static_cast<weather::Season>(
                seasonIndex(name)));
        if (documentJsonReadString(*weather, "preset", name))
            weatherSystem.setPreset(static_cast<weather::Preset>(
                presetIndex(name)));
        if (documentJsonReadString(*weather, "timeOfDay", name))
            weatherSystem.setTimeOfDay(static_cast<weather::TimeOfDay>(
                timeIndex(name)));
        weatherSystem.applyImmediately();
    }

    if (const geojson::Value* skyBlock = documentJsonMember(block, "sky");
        skyBlock && skyBlock->isObject())
        applySky(sky, *skyBlock);
    if (const geojson::Value* cloudBlock = documentJsonMember(block, "clouds");
        cloudBlock && cloudBlock->isObject())
        applyClouds(clouds, *cloudBlock);
    if (const geojson::Value* atmosphereBlock =
            documentJsonMember(block, "atmosphere");
        atmosphereBlock && atmosphereBlock->isObject())
        applyAtmosphere(atmosphere, *atmosphereBlock);
    if (const geojson::Value* fogBlock = documentJsonMember(block, "fog");
        fogBlock && fogBlock->isObject())
        applyAtmosphere(atmosphere, *fogBlock);
    if (const geojson::Value* windBlock = documentJsonMember(block, "wind");
        windBlock && windBlock->isObject())
        applyWind(wind, *windBlock);
    if (const geojson::Value* sunBlock = documentJsonMember(block, "sun");
        sunBlock && sunBlock->isObject()) {
        lighting::DirectionalLight* sun = nullptr;
        for (lighting::Light* light : lights.all()) {
            if (light && light->type() == lighting::LightType::Directional) {
                sun = static_cast<lighting::DirectionalLight*>(light);
                break;
            }
        }
        applySun(sun, *sunBlock);
    }
    if (const geojson::Value* lightBlock = documentJsonMember(block, "lights");
        lightBlock && lightBlock->isObject()) {
        for (lighting::Light* light : lights.all()) {
            if (!light || light->type() != lighting::LightType::Directional)
                continue;
            const std::string id = std::to_string(light->id());
            if (const geojson::Value* entry = documentJsonMember(*lightBlock, id.c_str());
                entry && entry->isObject()) {
                applySun(static_cast<lighting::DirectionalLight*>(light), *entry);
            } else if (const geojson::Value* fallback =
                           documentJsonMember(*lightBlock, "default");
                       fallback && fallback->isObject()) {
                applySun(static_cast<lighting::DirectionalLight*>(light),
                         *fallback);
            }
            break;
        }
    }
    if (const geojson::Value* snowBlock = documentJsonMember(block, "snow");
        snowBlock && snowBlock->isObject()) {
        applySnow(weatherSystem.snowSettings(), *snowBlock);
    }
    if (const geojson::Value* surfaceWaterBlock =
            documentJsonMember(block, "surfaceWater");
        surfaceWaterBlock && surfaceWaterBlock->isObject()) {
        applySurfaceWater(weatherSystem.surfaceWaterSettings(),
                          *surfaceWaterBlock);
    }
    if (const geojson::Value* dustBlock = documentJsonMember(block, "dust");
        dustBlock && dustBlock->isObject()) {
        applyDust(*dustBlock, weatherSystem.dustSettings());
    }
    if (volumetricSunlight) {
        if (const geojson::Value* volBlock =
                documentJsonMember(block, "volumetricSunlight");
            volBlock && volBlock->isObject()) {
            applyVolumetricSunlight(*volBlock, *volumetricSunlight);
        }
    }
}
