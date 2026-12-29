#include "src/app/controllers/AnimationAppSceneHost.hpp"
#include "src/world/scenes/SceneInitialEnvironmentApplicator.hpp"

#include <algorithm>
#include <cmath>
#include <map>

#include <glm/gtc/quaternion.hpp>

#include "src/app/MyApp.hpp"
#include "src/core/animation/AnimationJson.hpp"
#include "src/core/io/JsonWriter.hpp"
#include "src/core/animation/AnimationSimulationState.hpp"
#include "src/geometry/sdf/composition/BrushEntryJson.hpp"
#include "src/render/passes/vegetation/VegetationRenderer.hpp"
#include "src/render/passes/water/WaterRenderer.hpp"
#include "src/render/scene/SceneRenderer.hpp"
#include "src/world/lighting/DirectionalLight.hpp"
#include "src/world/lighting/LightCollection.hpp"
#include "src/world/scenes/Scene.hpp"
#include "src/world/weather/WeatherSystem.hpp"
#include "src/world/weather/SurfaceWaterSettings.hpp"

namespace {

geojson::Value object() {
    geojson::Value v; v.type = geojson::Value::Type::Object; return v;
}
bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}
bool readFloat(const geojson::Value& o, const char* key, float& out) {
    double d = 0.0;
    if (!animationJsonReadNumber(o, key, d)) return false;
    out = static_cast<float>(d);
    return true;
}
bool readBool(const geojson::Value& o, const char* key, bool& out) {
    return animationJsonReadBool(o, key, out);
}
bool readVec3(const geojson::Value* v, glm::vec3& out) {
    if (!v || !v->isArray() || v->array.size() < 3) return false;
    for (int i = 0; i < 3; ++i)
        if (!animationJsonIsFiniteNumber(v->array[static_cast<size_t>(i)])) return false;
    out = glm::vec3(static_cast<float>(v->array[0].number),
                    static_cast<float>(v->array[1].number),
                    static_cast<float>(v->array[2].number));
    return true;
}
bool readQuat(const geojson::Value* v, glm::quat& out) {
    if (!v || !v->isArray() || v->array.size() < 4) return false;
    for (int i = 0; i < 4; ++i)
        if (!animationJsonIsFiniteNumber(v->array[static_cast<size_t>(i)])) return false;
    out = glm::quat(static_cast<float>(v->array[0].number),
                    static_cast<float>(v->array[1].number),
                    static_cast<float>(v->array[2].number),
                    static_cast<float>(v->array[3].number));
    if (glm::dot(out, out) < 1e-12f) out = glm::quat(1, 0, 0, 0);
    return true;
}
void deepMerge(geojson::Value& target, const geojson::Value& patch) {
    if (!patch.isObject()) { target = patch; return; }
    if (!target.isObject()) target = object();
    for (const auto& [key, value] : patch.object) {
        geojson::Value* existing = animationJsonMutableMember(target, key.c_str());
        if (existing && existing->isObject() && value.isObject()) deepMerge(*existing, value);
        else animationJsonSetMember(target, key, value);
    }
}
geojson::Value stripMeta(const geojson::Value& value) {
    if (!value.isObject()) return value;
    geojson::Value out = object();
    for (const auto& [key, child] : value.object) {
        if (key == "commandId" || key == "commandType" || key == "time" ||
            key == "frame" || key == "sequence" || key == "seed") continue;
        animationJsonSetMember(out, key, child);
    }
    return out;
}
int presetIndex(const std::string& p) {
    static const char* names[] = {"Clear", "PartlyCloudy", "Overcast", "Rain", "Storm", "Fog", "Snow"};
    for (int i = 0; i < 7; ++i) if (p == names[i] || (p == "Partly Cloudy" && i == 1)) return i;
    return 1;
}
int seasonIndex(const std::string& s) {
    static const char* names[] = {"Spring", "Summer", "Autumn", "Winter"};
    for (int i = 0; i < 4; ++i) if (s == names[i]) return i;
    return 1;
}
int timeIndex(const std::string& t) {
    static const char* names[] = {"Dawn", "Morning", "Noon", "Afternoon", "Sunset", "Night"};
    for (int i = 0; i < 6; ++i) if (t == names[i]) return i;
    return 3;
}
void applySkyJson(SkySettings& sky, const geojson::Value& p) {
    glm::vec3 v3;
    if (readVec3(animationJsonMember(p, "horizonColor"), v3)) sky.horizonColor = v3;
    if (readVec3(animationJsonMember(p, "zenithColor"), v3)) sky.zenithColor = v3;
    readFloat(p, "warmth", sky.warmth);
    readFloat(p, "exponent", sky.exponent);
    readFloat(p, "sunFlare", sky.sunFlare);
    readFloat(p, "starIntensity", sky.stars.intensity);
    readFloat(p, "milkyWayIntensity", sky.stars.mapIntensity);
    readBool(p, "starMapEnabled", sky.stars.mapEnabled);
    readFloat(p, "moonBrightness", sky.moon.brightness);
    readBool(p, "moonEnabled", sky.moon.enabled);
    readFloat(p, "auroraIntensity", sky.aurora.intensity);
    readBool(p, "auroraEnabled", sky.aurora.enabled);
}
void applyMorphologyJson(const geojson::Value& parent, const char* key,
                         CloudMorphologySettings& morphology) {
    const geojson::Value* node = animationJsonMember(parent, key);
    if (!node || !node->isObject()) return;
    std::string profileText;
    if (animationJsonReadString(*node, "profile", profileText)) {
        CloudMorphologyProfile profile;
        if (cloudMorphologyProfileFromString(profileText, profile)) {
            morphology.profile = profile;
        }
    }
    readFloat(*node, "formationScale", morphology.formationScale);
    readFloat(*node, "verticalDevelopment", morphology.verticalDevelopment);
    readFloat(*node, "lobeScale", morphology.lobeScale);
    readFloat(*node, "structuralComplexity", morphology.structuralComplexity);
    readFloat(*node, "anvilDevelopment", morphology.anvilDevelopment);
    readFloat(*node, "edgeErosion", morphology.edgeErosion);
    readFloat(*node, "internalDensityVariation",
              morphology.internalDensityVariation);
    morphology.sanitize();
}

void applyCloudJson(CloudSettings& c, const geojson::Value& p) {
    readBool(p, "enabled", c.enabled);
    float low = c.lowCoverage, mid = c.midCoverage, high = c.highCoverage;
    if (readFloat(p, "lowCoverage", low)) c.lowCoverage = std::clamp(low, 0.0f, 1.0f);
    if (readFloat(p, "midCoverage", mid)) c.midCoverage = std::clamp(mid, 0.0f, 1.0f);
    if (readFloat(p, "highCoverage", high)) c.highCoverage = std::clamp(high, 0.0f, 1.0f);
    if (readFloat(p, "coverage", low)) {
        c.lowCoverage = std::clamp(low, 0.0f, 1.0f);
        c.midCoverage = std::clamp(low * 0.8f, 0.0f, 1.0f);
        c.highCoverage = std::clamp(low * 0.65f, 0.0f, 1.0f);
    }
    readFloat(p, "densityScale", c.densityScale);
    readFloat(p, "timeScale", c.timeScale);
    readFloat(p, "windResponse", c.windResponse);
    float h = 0.0f;
    if (readFloat(p, "lowBaseHeight", h)) c.lowBaseHeight = std::max(h, 50.0f);
    if (readFloat(p, "lowThickness", h)) c.lowThickness = std::max(h, 20.0f);
    if (readFloat(p, "midBaseHeight", h)) c.midBaseHeight = std::max(h, 100.0f);
    if (readFloat(p, "midThickness", h)) c.midThickness = std::max(h, 20.0f);
    if (readFloat(p, "highBaseHeight", h)) c.highBaseHeight = std::max(h, 200.0f);
    if (readFloat(p, "highThickness", h)) c.highThickness = std::max(h, 20.0f);
    readFloat(p, "exposure", c.exposure);
    readFloat(p, "shadowStrength", c.shadowStrength);
    float steps = static_cast<float>(c.raymarchSteps);
    if (readFloat(p, "raymarchSteps", steps))
        c.raymarchSteps = std::clamp(static_cast<int>(std::lround(steps)), 4, 32);
    float lightSteps = static_cast<float>(c.lightSteps);
    if (readFloat(p, "lightSteps", lightSteps))
        c.lightSteps = std::clamp(static_cast<int>(std::lround(lightSteps)), 1, 6);
    glm::vec3 tint;
    if (readVec3(animationJsonMember(p, "cloudTint"), tint)) c.cloudTint = tint;
    if (readVec3(animationJsonMember(p, "tint"), tint)) c.cloudTint = tint;
    readFloat(p, "directLightIntensity", c.directLightIntensity);
    readFloat(p, "multipleScattering", c.multipleScattering);
    readFloat(p, "internalLightAttenuation", c.internalLightAttenuation);
    readFloat(p, "densityLightingResponse", c.densityLightingResponse);
    readFloat(p, "ambientSkyContribution", c.ambientSkyContribution);
    readFloat(p, "moonlightContribution", c.moonlightContribution);
    readFloat(p, "lightningIllumination", c.lightningIllumination);
    c.directLightIntensity = std::clamp(c.directLightIntensity, 0.0f, 3.0f);
    c.multipleScattering = std::clamp(c.multipleScattering, 0.0f, 1.0f);
    c.internalLightAttenuation = std::clamp(c.internalLightAttenuation, 0.0f, 2.5f);
    c.densityLightingResponse = std::clamp(c.densityLightingResponse, 0.0f, 1.0f);
    c.ambientSkyContribution = std::clamp(c.ambientSkyContribution, 0.0f, 2.0f);
    c.moonlightContribution = std::clamp(c.moonlightContribution, 0.0f, 2.0f);
    c.lightningIllumination = std::clamp(c.lightningIllumination, 0.0f, 3.0f);
    readFloat(p, "lodFeaturePixels", c.lodFeaturePixels);
    readFloat(p, "lodTransitionWidth", c.lodTransitionWidth);
    readFloat(p, "lodCloseDetail", c.lodCloseDetail);
    readFloat(p, "lodMediumDetail", c.lodMediumDetail);
    readFloat(p, "lodDistantQuality", c.lodDistantQuality);
    readFloat(p, "shadowDetail", c.shadowDetail);
    c.lodFeaturePixels = std::clamp(c.lodFeaturePixels, 0.25f, 12.0f);
    c.lodTransitionWidth = std::clamp(c.lodTransitionWidth, 0.1f, 1.8f);
    c.lodCloseDetail = std::clamp(c.lodCloseDetail, 0.05f, 1.0f);
    c.lodMediumDetail = std::clamp(c.lodMediumDetail, 0.05f, 1.0f);
    c.lodDistantQuality = std::clamp(c.lodDistantQuality, 0.0f, 1.0f);
    c.shadowDetail = std::clamp(c.shadowDetail, 0.0f, 1.0f);
    readFloat(p, "cloudShadowOpticalDepth", c.cloudShadowOpticalDepth);
    readFloat(p, "cloudShadowOverlapFloor", c.cloudShadowOverlapFloor);
    c.cloudShadowOpticalDepth = std::clamp(c.cloudShadowOpticalDepth, 0.0f, 2.0f);
    c.cloudShadowOverlapFloor = std::clamp(c.cloudShadowOverlapFloor, 0.0f, 0.5f);
    applyMorphologyJson(p, "lowMorphology", c.lowMorphology);
    applyMorphologyJson(p, "midMorphology", c.midMorphology);
    applyMorphologyJson(p, "highMorphology", c.highMorphology);
}
void applyAtmosphereJson(AtmosphereSettings& a, const geojson::Value& p) {
    readBool(p, "enabled", a.enabled);
    readFloat(p, "density", a.density);
    readFloat(p, "distanceDensity", a.distanceDensity);
    readFloat(p, "scatteringScale", a.scatteringScale);
    readFloat(p, "sunScattering", a.sunScattering);
    readFloat(p, "ambientTinting", a.ambientTinting);
    readFloat(p, "noiseStrength", a.noiseStrength);
    readFloat(p, "planetRadiusKm", a.planetRadiusKm);
    readFloat(p, "atmosphereThicknessKm", a.atmosphereThicknessKm);
    readFloat(p, "aerosolDensity", a.aerosolDensity);
    readFloat(p, "visibilityKm", a.visibilityKm);
    readFloat(p, "cloudAtmosphereAttenuation", a.cloudAtmosphereAttenuation);
    a.planetRadiusKm = std::clamp(a.planetRadiusKm, 100.0f, 30000.0f);
    a.atmosphereThicknessKm = std::clamp(a.atmosphereThicknessKm, 5.0f, 500.0f);
    a.aerosolDensity = std::clamp(a.aerosolDensity, 0.0f, 4.0f);
    a.visibilityKm = std::clamp(a.visibilityKm, 1.0f, 200.0f);
    a.cloudAtmosphereAttenuation = std::clamp(a.cloudAtmosphereAttenuation, 0.0f, 1.0f);
    std::string scaleModeText;
    if (animationJsonReadString(p, "scaleMode", scaleModeText)) {
        AtmosphereScaleMode scaleMode;
        if (atmosphereScaleModeFromString(scaleModeText, scaleMode)) {
            a.scaleMode = scaleMode;
        }
    }
    glm::vec3 v3;
    if (readVec3(animationJsonMember(p, "color"), v3) ||
        readVec3(animationJsonMember(p, "fogColor"), v3)) a.color = v3;
}
void applyWindJson(weather::WindSettings& w, const geojson::Value& p) {
    readBool(p, "enabled", w.enabled);
    readFloat(p, "speed", w.speed);
    float amp = w.fbmAmplitude;
    if (readFloat(p, "amplitude", amp) || readFloat(p, "fbmAmplitude", amp))
        w.fbmAmplitude = std::max(0.0f, amp);
    readFloat(p, "strength", w.strength);
    readFloat(p, "fbmFrequency", w.fbmFrequency);
    readFloat(p, "fbmSeed", w.fbmSeed);
    readFloat(p, "gustStrength", w.gustStrength);
    readFloat(p, "turbulence", w.turbulence);
}
void applyWaterJson(WaterSettings& w, const geojson::Value& p) {
    glm::vec3 v3;
    if (readVec3(animationJsonMember(p, "waterColor"), v3) ||
        readVec3(animationJsonMember(p, "color"), v3)) w.waterColor = v3;
    readFloat(p, "waveAmplitude", w.waveAmplitude);
    readFloat(p, "waveSpeed", w.waveSpeed);
    readFloat(p, "wavePeriod", w.wavePeriod);
    readFloat(p, "refractionStrength", w.refractionStrength);
    readFloat(p, "fresnelPower", w.fresnelPower);
    readFloat(p, "transparency", w.transparency);
    readFloat(p, "reflectionStrength", w.reflectionStrength);
    readFloat(p, "tintShoreFadeDepth", w.tintShoreFadeDepth);
}
void applySnowJson(weather::SnowSettings& s, const geojson::Value& p) {
    readBool(p, "enabled", s.enabled);
    readFloat(p, "amount", s.amount);
    readFloat(p, "temperatureC", s.temperatureC);
    readFloat(p, "maxHeight", s.maxHeight);
    readFloat(p, "meltTempC", s.meltTempC);
    readFloat(p, "freezeTempC", s.freezeTempC);
    readFloat(p, "slopeStart", s.slopeStart);
    readFloat(p, "slopeFull", s.slopeFull);
}
void applySunJson(lighting::DirectionalLight* sun, const geojson::Value& p) {
    if (!sun) return;
    glm::vec3 v3;
    if (readVec3(animationJsonMember(p, "direction"), v3) &&
        glm::dot(v3, v3) > 1e-10f) sun->setDirection(glm::normalize(v3));
    if (readVec3(animationJsonMember(p, "color"), v3)) sun->setColor(v3);
    float f = 0.0f;
    if (readFloat(p, "intensity", f)) sun->setIntensity(f);
    float az = 0.0f, el = 0.0f;
    sun->getHorizonSpherical(az, el);
    bool changed = false;
    if (readFloat(p, "azimuth", f)) { az = f; changed = true; }
    if (readFloat(p, "azimuthDeg", f)) { az = f; changed = true; }
    if (readFloat(p, "elevation", f)) { el = f; changed = true; }
    if (readFloat(p, "elevationDeg", f)) { el = f; changed = true; }
    if (changed) sun->setFromHorizonSpherical(az, el);
}
} // namespace

void AnimationAppSceneHost::rebuildLogicalSidecar() {
    // Keep objects/materials/properties initialized.
    if (!objects_.isObject()) objects_ = object();
    if (!materials_.isObject()) materials_ = object();
    if (!properties_.isObject()) properties_ = object();
    if (!renderSettings_.isObject()) renderSettings_ = object();
    if (!simulationState_.isObject()) simulationState_ = object();
}

bool AnimationAppSceneHost::hostReset(const AnimationSceneRecipe& recipe,
                                      std::string* error) {
    if (!app_) return fail(error, "MyApp is unavailable");
    std::string recipeError;
    if (!recipe.validate(&recipeError)) return fail(error, recipeError);
    brushes_.clear();
    layers_.clear();
    objects_ = object();
    materials_ = object();
    properties_ = object();
    renderSettings_ = object();
    simulationState_ = object();
    brushApplications_.clear();
    sceneDomain_ = recipe.sceneType;

    // A non-referenced recipe that names the currently loaded built-in scene
    // (for example football-stadium) preserves the loader-authored octrees;
    // the scene geometry is regenerated from the registered builder rather
    // than serialized in the project. Only recipes for a different/unknown
    // non-referenced scene use the legacy clear-to-empty path.
    const scene::SceneType* activeType = app_->sceneManager_
        ? app_->sceneManager_->activeType() : nullptr;
    const bool liveBuiltInScene =
        recipe.sceneType != "referenced" && recipe.sceneType != "empty" &&
        activeType != nullptr && activeType->id == recipe.sceneType &&
        !app_->sceneContentLoading();
    if (recipe.sceneType != "referenced" && !liveBuiltInScene) {
        if (!app_->world || !app_->sceneRenderer)
            return fail(error, "scene renderer/world is not ready for recipe reconstruction");
        if (!app_->sceneContentLoading()) {
            // Lightweight logical/octree clear safe during update/UI callbacks:
            // never wait on frame fences from inside a frame. Existing mesh
            // slots are freed (deferred by the renderer) and the raymarch table
            // is marked dirty; the recipe/command log then rebuilds content.
            Scene& scene = app_->world->activeScene();
            app_->brushUndo_.clear();
            if (app_->sceneRenderer) {
                for (size_t i = 0; i < scene.layerCount(); ++i) {
                    if (Layer* layer = scene.layerAt(i))
                        app_->sceneRenderer->removeAllLayerMeshes(layer->id());
                }
            }
            app_->world->scene().resetAllLayers();
            {
                std::lock_guard<std::mutex> lock(app_->layersSyncMutex_);
                for (auto& collector : app_->collectors)
                    if (collector) collector->clear();
            }
            app_->markRaymarchWorldDirty();
            app_->raymarchDirty_ = true;
            app_->raymarchDirtyTime_ = 1.0f;
            app_->ensureLayerHandlers();
        }
        // Re-enable base layers deterministically.
        Scene& scene = app_->world->activeScene();
        for (size_t i = 0; i < scene.layerCount(); ++i) {
            if (Layer* layer = scene.layerAt(i)) {
                layer->setEnabled(true);
                layers_[std::to_string(layer->id())] = layer->id();
            }
        }
    } else {
        if (app_->world) {
            Scene& scene = app_->world->activeScene();
            for (size_t i = 0; i < scene.layerCount(); ++i) {
                if (Layer* layer = scene.layerAt(i))
                    layers_[std::to_string(layer->id())] = layer->id();
            }
        }
    }

    // Declared dynamic layers.
    for (const geojson::Value& layer : recipe.dynamicLayers) {
        if (!layer.isObject()) continue;
        std::string id;
        animationJsonReadString(layer, "layerId", id);
        if (id.empty()) animationJsonReadString(layer, "id", id);
        if (id.empty()) {
            const auto* idNode = animationJsonMember(layer, "id");
            if (idNode && animationJsonIsFiniteNumber(*idNode))
                id = std::to_string(
                    static_cast<long long>(std::llround(idNode->number)));
        }
        if (id.empty()) id = animationJsonString(
            animationJsonMember(layer, "name") ? *animationJsonMember(layer, "name")
                                               : geojson::Value{});
        if (id.empty()) id = std::to_string(layers_.size());
        std::string opError;
        if (layers_.count(id)) hostLayerOperation("configure", id, layer, &opError);
        else hostLayerOperation("add", id, layer, &opError);
    }
    // Declared objects/materials are logical sidecar data for the live host.
    for (const geojson::Value& obj : recipe.objects) {
        if (!obj.isObject()) continue;
        std::string id;
        animationJsonReadString(obj, "objectId", id);
        if (id.empty()) animationJsonReadString(obj, "id", id);
        if (id.empty()) id = "object_" + std::to_string(objects_.object.size() + 1);
        geojson::Value copy = obj;
        animationJsonSetMember(objects_, id, std::move(copy));
    }
    if (recipe.sceneConfiguration.isObject()) {
        if (const auto* objs = animationJsonMember(recipe.sceneConfiguration, "objects");
            objs && objs->isArray()) {
            for (const geojson::Value& obj : objs->array) {
                if (!obj.isObject()) continue;
                std::string id;
                animationJsonReadString(obj, "objectId", id);
                if (id.empty()) animationJsonReadString(obj, "id", id);
                if (id.empty()) id = "object_" + std::to_string(objects_.object.size() + 1);
                animationJsonSetMember(objects_, id, obj);
            }
        }
    }
    if (recipe.materials.isObject()) {
        for (const auto& [key, value] : recipe.materials.object)
            animationJsonSetMember(materials_, key, value);
    }
    // Initial environment and weather selection. Apply the weather palette
    // first (applyImmediately rewrites sky/clouds/atmosphere/sun/snow from the
    // selected season), then the explicit authored blocks as overrides so
    // they are not reset by the weather pass.
    if (recipe.initialEnvironment.isObject()) {
        std::string envError;
        bool weatherApplied = false;
        if (const auto* value = animationJsonMember(recipe.initialEnvironment, "weather")) {
            applyEnvironment("configure_weather", "default", *value, &envError);
            weatherApplied = true;
        }
        if (app_->activeWeather_) {
            app_->activeWeather_->setEnabled(true);
            if (!weatherApplied) app_->activeWeather_->applyImmediately();
        }
        for (const char* block : {"sky", "atmosphere", "clouds", "wind", "water",
                                  "sun", "moon", "snow", "fog"}) {
            if (const auto* value = animationJsonMember(recipe.initialEnvironment, block)) {
                std::string op = std::string("configure_") + block;
                if (std::string(block) == "sun" || std::string(block) == "moon") {
                    if (std::string(block) == "sun") applySunJson(app_->activeDirectionalLight(), *value);
                    else if (app_->sceneRenderer)
                        applySkyJson(app_->sceneRenderer->getSkySettings(),
                                     geojson::Value{});
                }
                applyEnvironment(op, "default", *value, &envError);
            }
        }
        if (const auto* lights = animationJsonMember(recipe.initialEnvironment, "lights");
            lights && lights->isObject()) {
            for (const auto& [id, value] : lights->object)
                applyEnvironment("configure_light", id, value, &envError);
        }
        if (app_->activeWeather_) {
            if (const auto* dust = animationJsonMember(recipe.initialEnvironment, "dust");
                dust && dust->isObject()) {
                SceneInitialEnvironmentApplicator::applyDust(
                    *dust, app_->activeWeather_->dustSettings());
            }
        }
        if (const auto* vol = animationJsonMember(recipe.initialEnvironment, "volumetricSunlight");
            vol && vol->isObject()) {
            SceneInitialEnvironmentApplicator::applyVolumetricSunlight(
                *vol, app_->settings.volumetricSunlight);
        }
        if (const auto* surfaceWater = animationJsonMember(
                recipe.initialEnvironment, "surfaceWater");
            surfaceWater && surfaceWater->isObject() && app_->activeWeather_) {
            weather::SurfaceWaterSettings& s =
                app_->activeWeather_->surfaceWaterSettings();
            readBool(*surfaceWater, "enabled", s.enabled);
            readFloat(*surfaceWater, "cellSize", s.cellSize);
            readFloat(*surfaceWater, "accumulationRate", s.accumulationRate);
            readFloat(*surfaceWater, "evaporationRate", s.evaporationRate);
            readFloat(*surfaceWater, "drainageRate", s.drainageRate);
            readFloat(*surfaceWater, "retention", s.retention);
            readFloat(*surfaceWater, "runoff", s.runoff);
            readFloat(*surfaceWater, "flowResistance", s.flowResistance);
            readFloat(*surfaceWater, "puddleThreshold", s.puddleThreshold);
            readFloat(*surfaceWater, "puddleSensitivity", s.puddleSensitivity);
            readFloat(*surfaceWater, "rippleIntensity", s.rippleIntensity);
            readFloat(*surfaceWater, "rippleDamping", s.rippleDamping);
            readFloat(*surfaceWater, "wetnessResponse", s.wetnessResponse);
            readFloat(*surfaceWater, "wetnessDryingRate", s.wetnessDryingRate);
            readFloat(*surfaceWater, "wetnessCapacity", s.wetnessCapacity);
            readFloat(*surfaceWater, "maxDepth", s.maxDepth);
            readFloat(*surfaceWater, "windExposure", s.windExposure);
            float v = static_cast<float>(s.tileCells);
            if (readFloat(*surfaceWater, "tileCells", v))
                s.tileCells = static_cast<int>(std::lround(v));
            v = static_cast<float>(s.poolTilesX);
            if (readFloat(*surfaceWater, "poolTilesX", v))
                s.poolTilesX = static_cast<int>(std::lround(v));
            v = static_cast<float>(s.poolTilesZ);
            if (readFloat(*surfaceWater, "poolTilesZ", v))
                s.poolTilesZ = static_cast<int>(std::lround(v));
            weather::clampSurfaceWaterSettings(s);
        }
    } else if (app_->activeWeather_) {
        app_->activeWeather_->setEnabled(true);
        app_->activeWeather_->applyImmediately();
    }
    rebuildLogicalSidecar();
    return true;
}

int AnimationAppSceneHost::resolveLayer(const std::string& layerId) const {
    auto it = layers_.find(layerId);
    if (it != layers_.end()) return it->second;
    try {
        size_t used = 0;
        const int parsed = std::stoi(layerId, &used);
        if (used == layerId.size()) return parsed;
    } catch (...) {}
    return -1;
}

bool AnimationAppSceneHost::hostConfigureScene(const std::string& domain,
                                               const geojson::Value& parameters,
                                               std::string* error) {
    (void)error;
    if (!app_) return false;
    geojson::Value payload = stripMeta(parameters);
    if (domain == "terrain") {
        if (app_->world) {
            // Persist logical terrain settings for deterministic inspection;
            // scene geometry rebuild remains owned by MyApp's scene builders.
        }
        return true;
    }
    if (const auto* props = animationJsonMember(payload, "properties"); props && props->isObject())
        payload = *props;
    if (const auto* cfg = animationJsonMember(payload, "sceneConfiguration");
        cfg && cfg->isObject()) payload = *cfg;
    if (const auto* camera = animationJsonMember(payload, "camera"); camera && camera->isObject()) {
        std::string e;
        hostCameraOperation("set_pose", *camera, &e);
    }
    if (const auto* render = animationJsonMember(payload, "renderSettings");
        render && render->isObject()) {
        std::string e;
        hostRenderOperation("configure_render", *render, &e);
    }
    return true;
}

bool AnimationAppSceneHost::hostLayerOperation(const std::string& operation,
                                               const std::string& layerId,
                                               const geojson::Value& parameters,
                                               std::string* error) {
    if (!app_ || !app_->world) return fail(error, "no active scene");
    Scene& scene = app_->world->activeScene();
    if (operation == "add") {
        // Replay against an already-existing layer configures it in place so
        // backward seeks/reconstruction are idempotent for layer records.
        if (layers_.count(layerId))
            return hostLayerOperation("configure", layerId, parameters, error);
        std::string name = layerId;
        animationJsonReadString(parameters, "name", name);
        std::string renderer;
        animationJsonReadString(parameters, "renderer", renderer);
        LayerRendererType type = renderer == "Water" ? LayerRendererType::Water :
                                 renderer == "Video" ? LayerRendererType::Video :
                                 LayerRendererType::Solid;
        // Idempotent by name: a loader-declared layer may already exist under
        // a stable id not present in the legacy string-only layer map.
        for (size_t i = 0; i < scene.layerCount(); ++i) {
            Layer* existing = scene.layerAt(i);
            if (existing && existing->name() == name) {
                layers_[layerId] = existing->id();
                return true;
            }
        }
        Layer* added = scene.addLayer(name, type);
        if (!added) return fail(error, "failed to add layer: " + layerId);
        layers_[layerId] = added->id();
        if (app_->sceneRenderer) app_->sceneRenderer->ensureLayerStates(static_cast<size_t>(added->id()) + 1);
        app_->syncLayers();
        return true;
    }
    const int id = resolveLayer(layerId);
    Layer* layer = id >= 0 ? scene.findLayer(id) : nullptr;
    if (!layer) return fail(error, "layer not found: " + layerId);
    if (operation == "remove") {
        if (layer->isGlobal()) return fail(error, "cannot remove global layer: " + layerId);
        if (app_->sceneRenderer) app_->sceneRenderer->removeAllLayerMeshes(layer->id());
        scene.removeLayer(*layer);
        layers_.erase(layerId);
        app_->syncLayers();
        return true;
    }
    if (operation == "configure") {
        std::string name;
        if (animationJsonReadString(parameters, "name", name) ||
            animationJsonReadString(parameters, "layerName", name))
            layer->setName(name);
        std::string renderer;
        if (animationJsonReadString(parameters, "renderer", renderer)) {
            if (renderer == "Water") layer->setRenderer(LayerRendererType::Water);
            else if (renderer == "Video") layer->setRenderer(LayerRendererType::Video);
            else layer->setRenderer(LayerRendererType::Solid);
        }
        bool enabled = layer->enabled();
        if (readBool(parameters, "enabled", enabled) ||
            readBool(parameters, "visible", enabled)) {
            const bool changed = layer->enabled() != enabled;
            layer->setEnabled(enabled);
            if (changed) app_->repopulateLayer(layer->id());
        }
        return true;
    }
    return fail(error, "unknown layer operation: " + operation);
}

bool AnimationAppSceneHost::hostObjectOperation(const std::string& operation,
                                                const std::string& objectId,
                                                const geojson::Value& parameters,
                                                std::string* error) {
    rebuildLogicalSidecar();
    std::string id = objectId;
    if (id.empty()) {
        const std::string prefix = operation == "add_vegetation" ? "vegetation_" :
            operation == "add_water" ? "water_" :
            operation == "add_road" ? "road_" : "object_";
        int n = 1;
        do { id = prefix + std::to_string(n++); }
        while (animationJsonMember(objects_, id.c_str()));
    }
    if (operation == "delete") {
        objects_.object.erase(std::remove_if(objects_.object.begin(), objects_.object.end(),
            [&](const auto& e) { return e.first == id; }), objects_.object.end());
        return true;
    }
    geojson::Value* existing = animationJsonMutableMember(objects_, id.c_str());
    if (!existing) {
        if (operation == "create" || operation.rfind("add_", 0) == 0) {
            geojson::Value fresh = stripMeta(parameters);
            if (!fresh.isObject()) fresh = object();
            animationJsonSetMember(objects_, id, std::move(fresh));
            return true;
        }
        return fail(error, "object not found: " + id);
    }
    if (operation == "set_visibility") {
        bool visible = true;
        if (readBool(parameters, "visible", visible) || readBool(parameters, "enabled", visible))
            animationJsonSetMember(*existing, "visible", [&] {
                geojson::Value b; b.type = geojson::Value::Type::Bool; b.boolean = visible; return b;
            }());
        return true;
    }
    if (operation == "set_material") {
        const auto* mat = animationJsonMember(parameters, "materialId");
        if (!mat) mat = animationJsonMember(parameters, "material");
        if (!mat) return fail(error, "SetObjectMaterial requires materialId");
        animationJsonSetMember(*existing, "materialId", *mat);
        return true;
    }
    geojson::Value patch = stripMeta(parameters);
    if (patch.isObject()) deepMerge(*existing, patch);
    return true;
}

bool AnimationAppSceneHost::hostMaterialOperation(const std::string& operation,
                                                  const std::string& materialId,
                                                  const geojson::Value& parameters,
                                                  std::string* error) {
    if (operation != "configure") return fail(error, "unknown material operation: " + operation);
    rebuildLogicalSidecar();
    geojson::Value* existing = animationJsonMutableMember(materials_, materialId.c_str());
    if (!existing) {
        animationJsonSetMember(materials_, materialId, object());
        existing = animationJsonMutableMember(materials_, materialId.c_str());
    }
    geojson::Value patch = stripMeta(parameters);
    if (patch.isObject()) deepMerge(*existing, patch);
    return true;
}

const BrushEntry* AnimationAppSceneHost::findBrush(const std::string& brushId) const {
    auto it = brushes_.find(brushId);
    return it == brushes_.end() ? nullptr : &it->second;
}

bool AnimationAppSceneHost::hostBrushOperation(const std::string& operation,
                                               const std::string& brushId,
                                               const geojson::Value& parameters,
                                               std::string* error) {
    if (brushId.empty()) return fail(error, "brush id is empty");
    // Animation brush records also feed the real selected-brush preview entry
    // so offline/recorded brush commands display the same SDF volume and
    // composite program that the apply path uses. Continuous
    // brush.preview.* tracks can then animate transform/material/opacity.
    auto syncPreviewEntry = [&](const BrushEntry& previewEntry) {
        if (!app_) return;
        if (app_->brushManager.entries.empty()) app_->brushManager.addEntry();
        app_->brushManager.selectedIndex = 0;
        if (BrushEntry* selected = app_->brushManager.getSelectedEntry())
            *selected = previewEntry;
    };
    if (operation == "create") {
        if (brushes_.count(brushId))
            return fail(error, "brush already exists: " + brushId);
        const auto* entryJson = animationJsonMember(parameters, "entry");
        if (!entryJson || !entryJson->isObject())
            return fail(error, "CreateBrush requires complete entry object");
        BrushEntry entry;
        std::string parseError;
        if (!brushEntryFromJson(*entryJson, entry, &parseError))
            return fail(error, "CreateBrush entry invalid: " + parseError);
        brushes_[brushId] = entry;
        syncPreviewEntry(entry);
        return true;
    }
    auto it = brushes_.find(brushId);
    if (it == brushes_.end()) return fail(error, "brush not found: " + brushId);
    BrushEntry& entry = it->second;
    if (operation == "edit") {
        const geojson::Value* patch = animationJsonMember(parameters, "entry");
        if (!patch) patch = animationJsonMember(parameters, "changes");
        if (!patch) patch = animationJsonMember(parameters, "patch");
        if (!patch || !patch->isObject())
            return fail(error, "EditBrush requires entry/changes/patch object");
        geojson::Value merged = brushEntryToJson(entry);
        deepMerge(merged, *patch);
        BrushEntry updated;
        std::string parseError;
        if (!brushEntryFromJson(merged, updated, &parseError))
            return fail(error, "EditBrush patch invalid: " + parseError);
        entry = updated;
        syncPreviewEntry(entry);
        return true;
    }
    if (operation == "move") {
        glm::vec3 position;
        if (readVec3(animationJsonMember(parameters, "position"), position) ||
            readVec3(animationJsonMember(parameters, "translate"), position)) {
            entry.translate = position;
            syncPreviewEntry(entry);
            return true;
        }
        glm::vec3 delta;
        if (!readVec3(animationJsonMember(parameters, "delta"), delta) &&
            !readVec3(animationJsonMember(parameters, "offset"), delta))
            return fail(error, "MoveBrush requires valid vec3 position/delta");
        entry.translate += delta;
        syncPreviewEntry(entry);
        return true;
    }
    if (operation == "rotate") {
        glm::quat q;
        const auto* rot = animationJsonMember(parameters, "rotation");
        if (!rot) rot = animationJsonMember(parameters, "rot");
        if (readQuat(rot, q)) {
            entry.rot = glm::normalize(q);
            syncPreviewEntry(entry);
            return true;
        }
        float yaw = entry.yaw, pitch = entry.pitch, roll = entry.roll;
        const auto* euler = animationJsonMember(parameters, "euler");
        if (euler && euler->isArray() && euler->array.size() >= 3) {
            yaw = static_cast<float>(euler->array[0].number);
            pitch = static_cast<float>(euler->array[1].number);
            roll = static_cast<float>(euler->array[2].number);
        } else {
            const bool delta = animationJsonMember(parameters, "delta") != nullptr;
            bool any = false;
            float v = 0.0f;
            if (readFloat(parameters, "yaw", v)) { yaw = delta ? yaw + v : v; any = true; }
            if (readFloat(parameters, "pitch", v)) { pitch = delta ? pitch + v : v; any = true; }
            if (readFloat(parameters, "roll", v)) { roll = delta ? roll + v : v; any = true; }
            if (!any) return fail(error, "RotateBrush requires rotation/euler/yaw/pitch/roll");
        }
        entry.yaw = yaw; entry.pitch = pitch; entry.roll = roll;
        const glm::quat qy = glm::angleAxis(glm::radians(yaw), glm::vec3(0, 1, 0));
        const glm::quat qp = glm::angleAxis(glm::radians(pitch), glm::vec3(1, 0, 0));
        const glm::quat qr = glm::angleAxis(glm::radians(roll), glm::vec3(0, 0, 1));
        entry.rot = glm::normalize(qy * qp * qr);
        syncPreviewEntry(entry);
        return true;
    }
    if (operation == "scale") {
        glm::vec3 scale;
        if (readVec3(animationJsonMember(parameters, "scale"), scale)) {
            if (scale.x <= 0.0f || scale.y <= 0.0f || scale.z <= 0.0f)
                return fail(error, "ScaleBrush scale must be positive");
            entry.scale = scale;
            syncPreviewEntry(entry);
            return true;
        }
        float factor = 0.0f;
        if (!readFloat(parameters, "factor", factor) || factor <= 0.0f)
            return fail(error, "ScaleBrush requires vec3 scale or positive factor");
        entry.scale *= factor;
        syncPreviewEntry(entry);
        return true;
    }
    if (operation == "set_operation") {
        double d = 0.0;
        if (animationJsonReadNumber(parameters, "sdfType", d)) {
            const int v = static_cast<int>(std::llround(d));
            if (v < 0 || v > 12) return fail(error, "sdfType out of range");
            entry.sdfType = v;
        }
        if (animationJsonReadNumber(parameters, "brushMode", d)) {
            const int v = static_cast<int>(std::llround(d));
            if (v < 0 || v > 2) return fail(error, "brushMode out of range");
            entry.brushMode = v;
        }
        std::string op;
        if (animationJsonReadString(parameters, "operation", op)) {
            if (op == "add" || op == "Add") entry.brushMode = 0;
            else if (op == "remove" || op == "Remove") entry.brushMode = 1;
            else if (op == "paint" || op == "Paint") entry.brushMode = 2;
            else return fail(error, "unknown brush operation: " + op);
        }
        if (animationJsonReadNumber(parameters, "targetLayer", d))
            entry.targetLayer = static_cast<int>(std::llround(d));
        if (animationJsonReadNumber(parameters, "materialIndex", d))
            entry.materialIndex = static_cast<int>(std::llround(d));
        syncPreviewEntry(entry);
        return true;
    }
    if (operation == "set_falloff") {
        readFloat(parameters, "minSize", entry.minSize);
        readBool(parameters, "useEffect", entry.useEffect);
        double d = 0.0;
        if (animationJsonReadNumber(parameters, "effectType", d))
            entry.effectType = static_cast<int>(std::llround(d));
        readFloat(parameters, "effectAmplitude", entry.effectAmplitude);
        readFloat(parameters, "effectFrequency", entry.effectFrequency);
        readFloat(parameters, "effectThreshold", entry.effectThreshold);
        readFloat(parameters, "effectCellSize", entry.effectCellSize);
        syncPreviewEntry(entry);
        return true;
    }
    if (operation == "set_material") {
        double d = 0.0;
        if (animationJsonReadNumber(parameters, "materialIndex", d))
            entry.materialIndex = static_cast<int>(std::llround(d));
        if (animationJsonReadNumber(parameters, "textureMixerId", d))
            entry.textureMixerId = static_cast<int>(std::llround(d));
        if (readVec3(animationJsonMember(parameters, "hsv"), entry.hsv)) {}
        readFloat(parameters, "opacity", entry.opacity);
        std::string path;
        if (animationJsonReadString(parameters, "svgPath", path)) entry.svgPath = path;
        readBool(parameters, "useSecondarySdf", entry.useSecondarySdf);
        syncPreviewEntry(entry);
        return true;
    }
    if (operation == "apply") {
        const auto* entryJson = animationJsonMember(parameters, "entry");
        if (!entryJson || !entryJson->isObject())
            return fail(error, "ApplyBrush requires complete entry snapshot");
        BrushEntry snapshot;
        std::string parseError;
        if (!brushEntryFromJson(*entryJson, snapshot, &parseError))
            return fail(error, "ApplyBrush snapshot invalid: " + parseError);
        glm::vec3 sweepStart = snapshot.translate;
        readVec3(animationJsonMember(parameters, "sweepStart"), sweepStart);
        if (!app_ || !app_->world || !app_->sceneRenderer)
            return fail(error, "scene is not ready to apply brush");
        Layer::Id targetLayer = static_cast<Layer::Id>(snapshot.targetLayer);
        if (!app_->world->activeScene().validLayer(targetLayer)) {
            if (auto mapped = layers_.find(std::to_string(snapshot.targetLayer)); mapped != layers_.end())
                targetLayer = mapped->second;
            else return fail(error, "invalid brush target layer");
        }
        app_->applyBrushEventToLayer(snapshot, sweepStart, targetLayer);
        app_->dispatchAllEvents();
        geojson::Value application = object();
        animationJsonSetMember(application, "brushId", [&] {
            geojson::Value v; v.type = geojson::Value::Type::String; v.string = brushId; return v;
        }());
        animationJsonSetMember(application, "entry", *entryJson);
        animationJsonSetMember(application, "targetLayer",
            [&] { geojson::Value v; v.type = geojson::Value::Type::Number; v.number = targetLayer; return v; }());
        brushApplications_.push_back(std::move(application));
        return true;
    }
    if (operation == "remove") {
        brushes_.erase(it);
        return true;
    }
    return fail(error, "unknown brush operation: " + operation);
}

bool AnimationAppSceneHost::applyEnvironment(const std::string& operation,
                                             const std::string& target,
                                             const geojson::Value& parameters,
                                             std::string* error) {
    if (!app_) return fail(error, "MyApp unavailable");
    geojson::Value payload = stripMeta(parameters);
    if (!payload.isObject()) payload = object();
    if (operation == "configure_sky") {
        if (app_->sceneRenderer) applySkyJson(app_->sceneRenderer->getSkySettings(), payload);
        return true;
    }
    if (operation == "configure_atmosphere" || operation == "configure_fog") {
        if (app_->sceneRenderer) applyAtmosphereJson(app_->sceneRenderer->getAtmosphereSettings(), payload);
        return true;
    }
    if (operation == "configure_clouds") {
        if (app_->sceneRenderer) applyCloudJson(app_->sceneRenderer->getCloudSettings(), payload);
        return true;
    }
    if (operation == "configure_wind") {
        if (app_->sceneRenderer && app_->sceneRenderer->vegetationRenderer)
            applyWindJson(app_->sceneRenderer->vegetationRenderer->getWindSettings(), payload);
        if (app_->world)
            applyWindJson(app_->activeEnvironment().wind, payload);
        return true;
    }
    if (operation == "configure_water") {
        for (WaterSettings& w : app_->waterParams) applyWaterJson(w, payload);
        if (app_->sceneRenderer && app_->sceneRenderer->waterRenderer) {
            for (size_t i = 0; i < app_->waterParams.size(); ++i)
                app_->sceneRenderer->waterRenderer->updateGPUParamsForLayer(
                    static_cast<uint32_t>(i), app_->waterParams[i]);
        }
        return true;
    }
    if (operation == "configure_snow") {
        if (app_->activeWeather_) applySnowJson(app_->activeWeather_->snowSettings(), payload);
        return true;
    }
    if (operation == "configure_sun") {
        applySunJson(app_->activeDirectionalLight(), payload);
        return true;
    }
    if (operation == "configure_light") {
        lighting::LightCollection* lights = app_->activeLightCollection();
        if (!lights) return true;
        lighting::DirectionalLight* sun = nullptr;
        if (target == "default" || target == "sun" || target.empty()) {
            sun = app_->activeDirectionalLight();
        } else {
            try {
                const uint32_t id = static_cast<uint32_t>(std::stoul(target));
                lighting::Light* light = lights->find(id);
                if (light && light->type() == lighting::LightType::Directional)
                    sun = static_cast<lighting::DirectionalLight*>(light);
            } catch (...) {}
        }
        if (sun) applySunJson(sun, payload);
        return true;
    }
    if (operation == "configure_moon") {
        if (app_->sceneRenderer) {
            // Moon fields are nested in SkySettings; apply the common set.
            SkySettings& sky = app_->sceneRenderer->getSkySettings();
            readFloat(payload, "brightness", sky.moon.brightness);
            readFloat(payload, "azimuthDeg", sky.moon.azimuthDeg);
            readFloat(payload, "elevationDeg", sky.moon.elevationDeg);
            readFloat(payload, "orbitPhaseDeg", sky.moon.orbitPhaseDeg);
            readFloat(payload, "orbitSpeed", sky.moon.orbitSpeed);
            readBool(payload, "enabled", sky.moon.enabled);
        }
        return true;
    }
    if (operation == "configure_weather") {
        if (!app_->activeWeather_) return true;
        weather::WeatherSystem& ws = *app_->activeWeather_;
        bool changed = false;
        std::string s;
        if (animationJsonReadString(payload, "preset", s)) {
            const int idx = presetIndex(s);
            ws.setPreset(static_cast<weather::Preset>(idx));
            changed = true;
        }
        if (animationJsonReadString(payload, "season", s)) {
            ws.setSeason(static_cast<weather::Season>(seasonIndex(s)));
            changed = true;
        }
        if (animationJsonReadString(payload, "timeOfDay", s)) {
            ws.setTimeOfDay(static_cast<weather::TimeOfDay>(timeIndex(s)));
            changed = true;
        }
        bool enabled = true;
        if (readBool(payload, "enabled", enabled)) {
            ws.setEnabled(enabled);
            changed = true;
        }
        float transition = 0.0f;
        if (readFloat(payload, "transitionSeconds", transition))
            ws.setTransitionSeconds(std::max(0.0f, transition));
        if (changed) ws.applyImmediately();
        return true;
    }
    if (operation == "set_weather_preset") {
        if (!app_->activeWeather_) return true;
        const auto* p = animationJsonMember(parameters, "preset");
        if (!p) p = animationJsonMember(parameters, "value");
        std::string s;
        int idx = 1;
        if (p && p->type == geojson::Value::Type::String) { s = p->string; idx = presetIndex(s); }
        else if (p && animationJsonIsFiniteNumber(*p))
            idx = std::clamp(static_cast<int>(std::llround(p->number)), 0, 6);
        else return fail(error, "SetWeatherPreset requires preset");
        app_->activeWeather_->setPreset(static_cast<weather::Preset>(idx));
        app_->activeWeather_->applyImmediately();
        return true;
    }
    if (operation == "set_weather_enabled") {
        if (!app_->activeWeather_) return true;
        const auto* v = animationJsonMember(parameters, "enabled");
        if (!v) v = animationJsonMember(parameters, "value");
        if (!v || v->type != geojson::Value::Type::Bool)
            return fail(error, "SetWeatherEnabled requires bool enabled");
        app_->activeWeather_->setEnabled(v->boolean);
        app_->activeWeather_->applyImmediately();
        return true;
    }
    if (operation == "set_time_of_day") {
        if (!app_->activeWeather_) return true;
        const auto* v = animationJsonMember(parameters, "timeOfDay");
        if (!v) v = animationJsonMember(parameters, "value");
        int idx = 3;
        if (v && v->type == geojson::Value::Type::String) idx = timeIndex(v->string);
        else if (v && animationJsonIsFiniteNumber(*v))
            idx = std::clamp(static_cast<int>(std::llround(v->number)), 0, 5);
        else return fail(error, "SetTimeOfDay requires timeOfDay");
        app_->activeWeather_->setTimeOfDay(static_cast<weather::TimeOfDay>(idx));
        app_->activeWeather_->applyImmediately();
        return true;
    }
    if (operation == "set_season") {
        if (!app_->activeWeather_) return true;
        const auto* v = animationJsonMember(parameters, "season");
        if (!v) v = animationJsonMember(parameters, "value");
        int idx = 1;
        if (v && v->type == geojson::Value::Type::String) idx = seasonIndex(v->string);
        else if (v && animationJsonIsFiniteNumber(*v))
            idx = std::clamp(static_cast<int>(std::llround(v->number)), 0, 3);
        else return fail(error, "SetSeason requires season");
        app_->activeWeather_->setSeason(static_cast<weather::Season>(idx));
        app_->activeWeather_->applyImmediately();
        return true;
    }
    return fail(error, "unknown environment operation: " + operation);
}

bool AnimationAppSceneHost::hostEnvironmentOperation(const std::string& operation,
                                                     const std::string& target,
                                                     const geojson::Value& parameters,
                                                     std::string* error) {
    return applyEnvironment(operation, target, parameters, error);
}

bool AnimationAppSceneHost::hostCameraOperation(const std::string& operation,
                                                const geojson::Value& parameters,
                                                std::string* error) {
    if (!app_) return fail(error, "MyApp unavailable");
    if (operation != "set_pose") return fail(error, "unknown camera operation: " + operation);
    glm::vec3 position;
    if (!readVec3(animationJsonMember(parameters, "position"), position))
        return fail(error, "SetCameraPose requires vec3 position");
    glm::quat orientation(1, 0, 0, 0);
    const auto* orient = animationJsonMember(parameters, "orientation");
    if (!orient) orient = animationJsonMember(parameters, "rotation");
    if (!readQuat(orient, orientation)) {
        glm::vec3 target;
        if (readVec3(animationJsonMember(parameters, "target"), target)) {
            glm::vec3 f = target - position;
            if (glm::dot(f, f) > 1e-10f) {
                f = glm::normalize(f);
                glm::vec3 up(0, 1, 0);
                glm::vec3 s = glm::cross(f, up);
                if (glm::dot(s, s) < 1e-8f) s = glm::cross(f, glm::vec3(0, 0, 1));
                if (glm::dot(s, s) > 1e-8f) {
                    s = glm::normalize(s);
                    const glm::vec3 u = glm::cross(s, f);
                    orientation = glm::normalize(glm::quat_cast(glm::mat3(s, u, -f)));
                }
            }
        }
    }
    app_->camera.setPose(position, orientation);
    if (app_->sceneManager_) { /* active camera is bound by reference */ }
    float fov = 0.0f;
    if (readFloat(parameters, "fov", fov) || readFloat(parameters, "fovY", fov))
        app_->animationFovOverride_ = std::clamp(fov, 5.0f, 170.0f);
    return true;
}

bool AnimationAppSceneHost::hostRenderOperation(const std::string& operation,
                                                const geojson::Value& parameters,
                                                std::string* error) {
    if (operation != "configure_render") return fail(error, "unknown render operation: " + operation);
    rebuildLogicalSidecar();
    geojson::Value payload = stripMeta(parameters);
    if (!payload.isObject()) return fail(error, "ConfigureRenderSettings parameters must be object");
    deepMerge(renderSettings_, payload);
    if (app_) {
        Settings& s = app_->settings;
        float f = 0.0f;
        double d = 0.0;
        if (animationJsonReadNumber(payload, "exposure", d) && app_->sceneRenderer)
            app_->sceneRenderer->getCloudSettings().exposure = static_cast<float>(d);
        if (readFloat(payload, "cloudCoverage", f) && app_->sceneRenderer)
            app_->sceneRenderer->getCloudSettings().lowCoverage = std::clamp(f, 0.0f, 1.0f);
        (void)s;
    }
    return true;
}

bool AnimationAppSceneHost::hostPropertyOperation(const std::string& operation,
                                                  const std::string& target,
                                                  const geojson::Value& parameters,
                                                  std::string* error) {
    if (operation != "set") return fail(error, "unknown property operation: " + operation);
    if (target.empty()) return fail(error, "property target is empty");
    rebuildLogicalSidecar();
    const auto* value = animationJsonMember(parameters, "value");
    if (!value) value = animationJsonMember(parameters, "parameters");
    if (!value) return fail(error, "SetProperty requires value");
    animationJsonSetMember(properties_, target, *value);
    return true;
}

bool AnimationAppSceneHost::applySimulationState(const geojson::Value& stateJson,
                                                 std::string* error) {
    AnimationSimulationState state;
    if (!AnimationSimulationState::readJson(stateJson, state, error)) return false;
    if (app_) {
        weather::WeatherSystem* ws = app_->activeWeather_;
        if (ws) {
            if (static_cast<int>(ws->preset()) != state.presetIndex) {
                ws->setPreset(static_cast<weather::Preset>(std::clamp(state.presetIndex, 0, 6)));
                ws->applyImmediately();
            }
            if (static_cast<int>(ws->season()) != state.seasonIndex) {
                ws->setSeason(static_cast<weather::Season>(std::clamp(state.seasonIndex, 0, 3)));
                ws->applyImmediately();
            }
            if (static_cast<int>(ws->timeOfDay()) != state.timeOfDayIndex) {
                ws->setTimeOfDay(static_cast<weather::TimeOfDay>(std::clamp(state.timeOfDayIndex, 0, 5)));
                ws->applyImmediately();
            }
            ws->setEnabled(state.weatherEnabled);
            weather::SnowSettings& snow = ws->snowSettings();
            snow.amount = static_cast<float>(state.snow);
            snow.enabled = state.snow > 0.001 || state.seasonIndex == 3;
        }
        if (app_->sceneRenderer) {
            CloudSettings& clouds = app_->sceneRenderer->getCloudSettings();
            clouds.lowCoverage = std::clamp(static_cast<float>(state.cloudCoverage), 0.0f, 1.0f);
            clouds.midCoverage = std::clamp(static_cast<float>(state.cloudCoverage * 0.8), 0.0f, 1.0f);
            clouds.highCoverage = std::clamp(static_cast<float>(state.cloudCoverage * 0.65), 0.0f, 1.0f);
            AtmosphereSettings& atmo = app_->sceneRenderer->getAtmosphereSettings();
            atmo.density = static_cast<float>(std::max(0.0, state.fogDensity));
            if (app_->sceneRenderer->vegetationRenderer) {
                weather::WindSettings& wind = app_->sceneRenderer->vegetationRenderer->getWindSettings();
                wind.speed = static_cast<float>(std::max(0.0, state.windSpeed));
                wind.fbmAmplitude = static_cast<float>(std::max(0.0, state.windAmplitude));
                wind.fbmSeed = static_cast<float>(state.seed % 1000003u) * 0.001f;
            }
        }
        for (WaterSettings& w : app_->waterParams) {
            w.waveAmplitude = static_cast<float>(std::max(0.0, state.waterWaveAmplitude));
        }
        if (app_->sceneRenderer && app_->sceneRenderer->waterRenderer) {
            for (size_t i = 0; i < app_->waterParams.size(); ++i)
                app_->sceneRenderer->waterRenderer->updateGPUParamsForLayer(
                    static_cast<uint32_t>(i), app_->waterParams[i]);
        }
        if (lighting::DirectionalLight* sun = app_->activeDirectionalLight()) {
            sun->setFromHorizonSpherical(static_cast<float>(state.sunAzimuthDeg),
                                         static_cast<float>(state.sunElevationDeg));
        }
    }
    simulationState_ = stateJson;
    return true;
}

bool AnimationAppSceneHost::hostApplySimulation(const geojson::Value& simulationState,
                                                const AnimationSimulationConfig& config,
                                                std::string* error) {
    (void)config;
    return applySimulationState(simulationState, error);
}

bool AnimationAppSceneHost::hostReadBrush(const std::string& brushId,
                                          geojson::Value& entryOut) const {
    auto it = brushes_.find(brushId);
    if (it == brushes_.end()) return false;
    entryOut = brushEntryToJson(it->second);
    return true;
}

uint64_t AnimationAppSceneHost::hostLogicalStateHash() const {
    JsonWriter w;
    w.beginObject();
    w.key("brushes");
    w.beginObject();
    for (const auto& [id, entry] : brushes_) {
        w.key(id);
        animationWriteJson(w, brushEntryToJson(entry));
    }
    w.endObject();
    w.key("objects"); animationWriteJson(w, objects_);
    w.key("materials"); animationWriteJson(w, materials_);
    w.key("properties"); animationWriteJson(w, properties_);
    w.key("renderSettings"); animationWriteJson(w, renderSettings_);
    w.key("simulation"); animationWriteJson(w, simulationState_);
    w.key("applications");
    w.beginArray();
    for (const auto& app : brushApplications_) animationWriteJson(w, app);
    w.endArray();
    w.endObject();
    return animationJsonHash(animationJsonParseOrNull(w.str()));
}
