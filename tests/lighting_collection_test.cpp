#include <cmath>
#include <cstdint>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "lighting/DirectionalLight.hpp"
#include "lighting/LightCollection.hpp"
#include "lighting/PointLight.hpp"
#include "scenes/SceneEnvironment.hpp"
#include "scenes/SceneLightPresets.hpp"
#include "scenes/SceneType.hpp"
#include "vulkan/ubo/LightingUpload.hpp"
#include "weather/WeatherSystem.hpp"

namespace {

int failures = 0;
int checks = 0;

void check(bool value, const char* what) {
    ++checks;
    if (!value) {
        ++failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

bool near(float a, float b, float eps = 1.0e-5f) {
    return std::fabs(a - b) <= eps;
}

bool near(const glm::vec3& a, const glm::vec3& b, float eps = 1.0e-5f) {
    return near(a.x, b.x, eps) && near(a.y, b.y, eps) &&
           near(a.z, b.z, eps);
}


void testCollectionBasics() {    lighting::LightCollection lights;
    check(lights.empty(), "new collection is empty");

    lighting::DirectionalLight* sun = lights.addDirectional(
        "Sun", glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(1.0f, 1.0f, 0.9f), 2.0f);
    lighting::PointLight* point = lights.addPoint(
        "Lamp", glm::vec3(3.0f, 4.0f, 5.0f), glm::vec3(1.0f, 0.2f, 0.1f),
        500.0f, glm::vec3(1.0f, 0.09f, 0.032f), 100.0f);

    check(lights.size() == 2, "two lights were added");
    check(sun != nullptr && point != nullptr, "factory returned lights");
    check(sun->id() != point->id(), "ids are unique");
    check(sun->type() == lighting::LightType::Directional,
          "first light is directional");
    check(point->type() == lighting::LightType::Point, "second light is point");
    check(lights.firstDirectional() == sun, "firstDirectional returns the sun");
    check(lights.firstEnabledDirectional() == sun,
          "firstEnabledDirectional returns the enabled sun");
    check(near(sun->getColor(), glm::vec3(1.0f, 1.0f, 0.9f)),
          "directional colour round-trips");
    check(near(sun->getIntensity(), 2.0f), "directional intensity round-trips");
    check(near(point->getPosition(), glm::vec3(3.0f, 4.0f, 5.0f)),
          "point position round-trips");
    check(near(point->getIntensity(), 500.0f), "point intensity round-trips");
    check(near(point->getRange(), 100.0f), "point range round-trips");

    // Spherical authoring convention: +45 above the horizon must produce a
    // direction with negative Y (light shines down into the scene).
    sun->setFromHorizonSpherical(45.0f, 45.0f);
    check(sun->getDirection().y < -0.5f,
          "horizon elevation is negated into direction space");
    float azimuth = 0.0f, elevation = 0.0f;
    sun->getHorizonSpherical(azimuth, elevation);
    check(near(azimuth, 45.0f, 1.0e-3f), "azimuth round-trips");
    check(near(elevation, 45.0f, 1.0e-3f), "horizon elevation round-trips");

    // A zero direction must not produce NaN; fallback is straight down.
    sun->setDirection(glm::vec3(0.0f));
    check(std::isfinite(sun->getDirection().x) &&
              std::isfinite(sun->getDirection().y) &&
              std::isfinite(sun->getDirection().z),
          "zero direction is finite");
    check(near(sun->getDirection(), glm::vec3(0.0f, -1.0f, 0.0f)),
          "zero direction falls back to -Y");

    // Attenuation formula and edge cases.
    check(near(point->attenuationAt(0.0f), 1.0f),
          "attenuation at zero distance is finite");
    const float d = 10.0f;
    const float expected = 1.0f / (1.0f + 0.09f * d + 0.032f * d * d);
    check(near(point->attenuationAt(d), expected),
          "attenuation matches kc + kl*d + kq*d^2");
    point->setAttenuation(glm::vec3(0.0f));
    check(std::isfinite(point->attenuationAt(0.0f)),
          "zero coefficients stay finite");

    sun->setEnabled(false);
    check(lights.firstEnabledDirectional() == nullptr,
          "disabled directional is not the enabled primary");
    check(lights.firstDirectional() == sun,
          "disabled directional is still the weather target");
    sun->setEnabled(true);

    check(lights.remove(point->id()), "remove point returns true");
    check(lights.size() == 1, "remove drops the light");
    check(!lights.remove(99999u), "removing a missing id returns false");
}

void testDuplicate() {
    lighting::LightCollection lights;
    lighting::PointLight* source = lights.addPoint(
        "Source", glm::vec3(1.0f, 2.0f, 3.0f), glm::vec3(0.2f, 0.4f, 0.9f),
        42.0f, glm::vec3(0.5f, 0.25f, 0.125f), 77.0f);
    source->setEnabled(false);
    source->setCastShadows(false);

    lighting::Light* copy = lights.duplicate(source->id());
    check(copy != nullptr, "duplicate returns a light");
    check(copy != source, "duplicate is a distinct instance");
    check(copy->id() != source->id(), "duplicate gets a new id");
    check(copy->name().find("Copy") != std::string::npos,
          "duplicate name carries a Copy suffix");
    const auto& point = static_cast<const lighting::PointLight&>(*copy);
    check(near(point.getPosition(), glm::vec3(1.0f, 2.0f, 3.0f)),
          "duplicate copies position");
    check(near(point.getAttenuation(), glm::vec3(0.5f, 0.25f, 0.125f)),
          "duplicate copies attenuation");
    check(near(point.getRange(), 77.0f), "duplicate copies range");
    check(!copy->enabled(), "duplicate copies enabled state");
    check(!copy->castShadows(), "duplicate copies shadow state");
    check(copy->type() == lighting::LightType::Point,
          "duplicate preserves type");
}

void testIsolation() {
    lighting::LightCollection a;
    lighting::LightCollection b;
    lighting::DirectionalLight* sunA = a.addDirectional(
        "A Sun", glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(1.0f), 1.0f);
    lighting::PointLight* pointB = b.addPoint(
        "B Lamp", glm::vec3(8.0f, 9.0f, 10.0f), glm::vec3(0.1f, 0.2f, 1.0f),
        9.0f, glm::vec3(1.0f, 0.0f, 0.0f), 50.0f);
    check(a.size() == 1 && b.size() == 1, "collections start independent");
    check(sunA->id() == pointB->id(), "per-scene ids may coincide");

    sunA->setIntensity(4.0f);
    pointB->setIntensity(5.0f);
    check(near(a.firstDirectional()->getIntensity(), 4.0f),
          "editing scene A keeps its value");
    check(near(static_cast<lighting::PointLight*>(b.all().front())->getIntensity(),
               5.0f),
          "editing scene B keeps its value");

    check(a.remove(sunA->id()), "delete in A succeeds");
    check(a.empty(), "A is empty after deletion");
    check(b.size() == 1, "deleting in A does not touch B");
    check(b.find(pointB->id()) == pointB, "B keeps its light");

    b.clear();
    check(b.empty(), "clear empties only its own collection");
}

void testSerializationRoundTrip() {
    lighting::LightCollection source;
    lighting::DirectionalLight* sun = source.addDirectional(
        "Key", glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.9f, 0.8f, 0.7f), 1.25f);
    sun->setFromHorizonSpherical(210.0f, 38.0f);
    sun->setCastShadows(false);
    lighting::PointLight* point = source.addPoint(
        "Fill", glm::vec3(-10.0f, 20.0f, 30.0f), glm::vec3(0.1f, 0.7f, 0.3f),
        850.0f, glm::vec3(1.0f, 0.12f, 0.05f), 640.0f);
    point->setEnabled(false);

    std::stringstream stream(std::ios::in | std::ios::out | std::ios::binary);
    source.save(stream);

    lighting::LightCollection restored;
    restored.addPoint("Old", glm::vec3(1.0f), glm::vec3(1.0f), 1.0f);
    stream.seekg(0);
    check(restored.load(stream), "saved light block loads");
    check(restored.size() == 2, "loaded collection has both lights");

    const lighting::DirectionalLight* restoredSun = restored.firstDirectional();
    check(restoredSun != nullptr, "loaded collection has a directional");
    check(restoredSun->name() == "Key", "loaded directional name");
    check(near(restoredSun->getColor(), glm::vec3(0.9f, 0.8f, 0.7f)),
          "loaded directional colour");
    check(near(restoredSun->getIntensity(), 1.25f),
          "loaded directional intensity");
    check(!restoredSun->castShadows(), "loaded directional shadow flag");

    const auto* restoredPoint =
        static_cast<const lighting::PointLight*>(restored.all().back());
    check(restoredPoint->name() == "Fill", "loaded point name");
    check(near(restoredPoint->getPosition(), glm::vec3(-10.0f, 20.0f, 30.0f)),
          "loaded point position");
    check(near(restoredPoint->getAttenuation(), glm::vec3(1.0f, 0.12f, 0.05f)),
          "loaded point attenuation");
    check(near(restoredPoint->getRange(), 640.0f), "loaded point range");
    check(!restoredPoint->enabled(), "loaded point enabled flag");

    // Truncated input must be rejected and must not destroy the live set.
    std::string bytes = stream.str();
    bytes.resize(bytes.size() / 2);
    std::stringstream truncated(bytes, std::ios::in | std::ios::binary);
    check(!restored.load(truncated), "truncated light block is rejected");
    check(restored.size() == 2, "rejected load keeps the previous collection");

    // Unknown type is rejected safely.
    std::stringstream unknown(std::ios::in | std::ios::out | std::ios::binary);
    const uint32_t version = 1;
    const uint32_t count = 1;
    unknown.write(reinterpret_cast<const char*>(&version), sizeof(version));
    unknown.write(reinterpret_cast<const char*>(&count), sizeof(count));
    const uint8_t badType = 99;
    const uint32_t badId = 1;
    const uint32_t nameLength = 1;
    const uint8_t enabled = 1;
    const uint8_t shadows = 1;
    unknown.write(reinterpret_cast<const char*>(&badType), sizeof(badType));
    unknown.write(reinterpret_cast<const char*>(&badId), sizeof(badId));
    unknown.write(reinterpret_cast<const char*>(&nameLength), sizeof(nameLength));
    unknown.put('X');
    unknown.write(reinterpret_cast<const char*>(&enabled), sizeof(enabled));
    unknown.write(reinterpret_cast<const char*>(&shadows), sizeof(shadows));
    unknown.seekg(0);
    check(!restored.load(unknown), "unknown light type is rejected");
    check(restored.size() == 2, "unknown type keeps the previous collection");
}

void testGpuPacking() {
    lighting::LightCollection lights;
    lighting::DirectionalLight* sun = lights.addDirectional(
        "Sun", glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(1.0f, 0.8f, 0.6f), 2.0f);
    sun->setFromHorizonSpherical(180.0f, 45.0f);
    lights.addDirectional("Fill", glm::vec3(0.0f, -1.0f, 0.0f),
                          glm::vec3(0.2f, 0.3f, 0.4f), 0.5f)
        ->setEnabled(false);
    lighting::PointLight* point = lights.addPoint(
        "Lamp", glm::vec3(5.0f, 6.0f, 7.0f), glm::vec3(0.3f, 0.6f, 0.9f), 100.0f,
        glm::vec3(1.0f, 0.09f, 0.032f), 42.0f);
    point->setCastShadows(false);

    UniformObject ubo;
    // Publish stale values first: packing must overwrite them.
    ubo.lightDirection = glm::vec3(0.0f, 1.0f, 0.0f);
    ubo.lightColor = glm::vec3(9.0f);
    ubo.lightCounts = glm::uvec4(99u);
    fillLightingUniform(ubo, lights);

    check(ubo.lightCounts.x == 1u, "one enabled directional is uploaded");
    check(ubo.lightCounts.y == 1u, "one enabled point is uploaded");
    check(near(ubo.lightDirection, sun->getDirection()),
          "primary directional fills legacy lightDirection");
    check(near(ubo.lightElevation, sun->getDirection().y),
          "primary directional fills lightElevation");
    check(near(ubo.lightColor, glm::vec3(2.0f, 1.6f, 1.2f)),
          "primary directional colour includes intensity");
    check(near(ubo.directionalLights[0].colorShadow.w, 1.0f),
          "directional shadow flag is packed");
    check(near(glm::vec3(ubo.pointLights[0].positionRange),
               glm::vec3(5.0f, 6.0f, 7.0f)),
          "point position is packed");
    check(near(ubo.pointLights[0].positionRange.w, 42.0f),
          "point range is packed");
    check(near(ubo.pointLights[0].colorShadow.w, 0.0f),
          "point shadow opt-out is packed");
    check(near(ubo.pointLights[0].attenuation.x, 1.0f),
          "point attenuation constant is packed");

    // Disabling the primary sun makes the legacy path night-safe and uploads
    // only the remaining lights.
    sun->setEnabled(false);
    fillLightingUniform(ubo, lights);
    check(ubo.lightCounts.x == 0u, "disabled directional is omitted");
    check(ubo.lightCounts.y == 1u, "point light remains");
    check(near(ubo.lightColor, glm::vec3(0.0f)), "no sun -> zero light colour");
    check(ubo.lightElevation > 0.0f, "no sun -> night-safe elevation");

    // A second scene must not inherit the first scene's lighting.
    lighting::LightCollection other;
    other.addPoint("Other", glm::vec3(1.0f, 2.0f, 3.0f), glm::vec3(1.0f), 1.0f);
    fillLightingUniform(ubo, other);
    check(ubo.lightCounts.x == 0u && ubo.lightCounts.y == 1u,
          "second scene uploads its own counts");
    check(near(glm::vec3(ubo.pointLights[0].positionRange),
               glm::vec3(1.0f, 2.0f, 3.0f)),
          "second scene overwrites the previous point data");
    check(near(ubo.lightColor, glm::vec3(0.0f)),
          "second scene does not leak the previous sun");
}

void testScenePresets() {
    const std::vector<std::string> types = {
        scene::kEmptyType,         scene::kMainType,
        scene::kOpenWorldType,     scene::kLisbonType,
        scene::kMadeiraType,       scene::kTestType,
        scene::kMusicType,         scene::kPatternTestType,
        scene::kBlendTestType,     scene::kDisplacementTestType,
        scene::kLightingTestType,  "custom-unknown"};

    size_t pointLightsInLightingTest = 0;
    size_t totalPoints = 0;
    std::vector<size_t> counts;
    for (const std::string& type : types) {
        lighting::LightCollection lights;
        scene::applySceneLightPreset(lights, type);
        check(!lights.empty(), "every scene preset creates lights");
        check(lights.firstDirectional() != nullptr,
              "every scene preset has a directional light");
        size_t points = 0;
        for (lighting::Light* light : lights.all()) {
            if (light->type() == lighting::LightType::Point) ++points;
        }
        totalPoints += points;
        counts.push_back(lights.size());
        if (type == scene::kLightingTestType) {
            pointLightsInLightingTest = points;
        }
    }
    check(pointLightsInLightingTest >= 2,
          "lighting test has multiple point lights");
    check(totalPoints > 0, "some scenes own point lights");
    bool different = false;
    for (size_t count : counts) {
        if (count != counts.front()) different = true;
    }
    check(different, "scene presets are not all identical");

    // Re-applying a preset replaces (never appends to) the collection.
    lighting::LightCollection lights;
    scene::applySceneLightPreset(lights, scene::kMainType);
    const size_t first = lights.size();
    scene::applySceneLightPreset(lights, scene::kMainType);
    check(lights.size() == first, "re-applying a preset does not duplicate");
}

void testSceneEnvironments() {
    // Two independent scene documents: weather selections must not leak.
    SceneEnvironment a;
    SceneEnvironment b;
    check(!a.initialized && !b.initialized, "fresh scenes start uninitialized");

    lighting::LightCollection lightsA;
    lighting::LightCollection lightsB;
    lightsA.addDirectional("A Sun", glm::vec3(0.0f, -1.0f, 0.0f),
                           glm::vec3(1.0f), 1.0f);
    lightsB.addDirectional("B Sun", glm::vec3(0.0f, -1.0f, 0.0f),
                           glm::vec3(1.0f), 1.0f);

    SkySettings liveSky;
    CloudSettings liveClouds;
    AtmosphereSettings liveAtmosphere;
    std::vector<WaterSettings> liveWater(1);
    weather::WindSettings liveWind;

    auto targetsFor = [&](lighting::LightCollection& lights) {
        weather::WeatherSystem::Targets targets;
        targets.lights = &lights;
        targets.sky = &liveSky;
        targets.clouds = &liveClouds;
        targets.atmosphere = &liveAtmosphere;
        targets.water = &liveWater;
        targets.wind = &liveWind;
        return targets;
    };

    a.weather.rebindTargets(targetsFor(lightsA));
    a.weather.setTransitionSeconds(0.0f);
    a.weather.setSeason(weather::Season::Winter);
    a.weather.setTimeOfDay(weather::TimeOfDay::Night);
    check(a.weather.season() == weather::Season::Winter,
          "scene A keeps its own season");
    check(a.weather.timeOfDay() == weather::TimeOfDay::Night,
          "scene A keeps its own time of day");
    copyLiveToSceneEnvironment(a, liveSky, liveClouds, liveAtmosphere,
                               liveWater, liveWind);
    check(a.initialized, "capturing marks the scene environment initialized");

    // Scene B starts with the default selection and must not inherit A's.
    liveSky.horizonColor = glm::vec3(0.9f, 0.1f, 0.2f);
    b.weather.rebindTargets(targetsFor(lightsB));
    check(b.weather.season() == weather::Season::Summer,
          "scene B keeps the default season, not A's winter");
    check(b.weather.timeOfDay() == weather::TimeOfDay::Afternoon,
          "scene B keeps the default time, not A's night");

    b.weather.setSeason(weather::Season::Spring);
    b.weather.setTimeOfDay(weather::TimeOfDay::Morning);
    copyLiveToSceneEnvironment(b, liveSky, liveClouds, liveAtmosphere,
                               liveWater, liveWind);
    check(b.weather.season() == weather::Season::Spring,
          "scene B records its own season");

    // Restoring A after B must bring A's blocks and selection back.
    SkySettings reusedSky;
    CloudSettings reusedClouds;
    AtmosphereSettings reusedAtmosphere;
    std::vector<WaterSettings> reusedWater;
    weather::WindSettings reusedWind;
    copySceneEnvironmentToLive(a, reusedSky, reusedClouds, reusedAtmosphere,
                               reusedWater, reusedWind);
    check(reusedSky.horizonColor == a.sky.horizonColor,
          "restore copies the scene's sky block");
    check(reusedWater.size() == liveWater.size(),
          "restore copies the scene's water layers");
    check(a.weather.season() == weather::Season::Winter,
          "restoring A does not modify its WeatherSystem state");
    check(b.weather.season() == weather::Season::Spring,
          "restoring A does not modify B's WeatherSystem state");

    // Rebinding targets (scene activation) preserves the selection and cancels
    // any in-flight transition.
    a.weather.rebindTargets(targetsFor(lightsA));
    check(a.weather.season() == weather::Season::Winter,
          "rebind keeps the scene's authored season");
    check(!a.weather.transitioning(), "rebind cancels a stale transition");
}

void testEnvironmentSerialization() {
    SceneEnvironment source;
    source.initialized = true;
    source.sky.horizonColor = glm::vec3(0.71f, 0.42f, 0.23f);
    source.sky.zenithColor = glm::vec3(0.11f, 0.22f, 0.53f);
    source.clouds.lowCoverage = 0.63f;
    source.clouds.cloudTint = glm::vec3(0.8f, 0.7f, 0.6f);
    source.atmosphere.density = 0.00031f;
    source.atmosphere.color = glm::vec3(0.4f, 0.5f, 0.6f);
    source.water.resize(2);
    source.water[0].waterColor = glm::vec3(0.03f, 0.31f, 0.12f);
    source.water[1].reflectionStrength = 0.77f;
    source.wind.fbmAmplitude = 13.5f;
    source.wind.enabled = false;

    lighting::LightCollection lights;
    lights.addDirectional("Sun", glm::vec3(0.0f, -1.0f, 0.0f));
    SkySettings liveSky;
    CloudSettings liveClouds;
    AtmosphereSettings liveAtmosphere;
    std::vector<WaterSettings> liveWater(2);
    weather::WindSettings liveWind;
    weather::WeatherSystem::Targets targets;
    targets.lights = &lights;
    targets.sky = &liveSky;
    targets.clouds = &liveClouds;
    targets.atmosphere = &liveAtmosphere;
    targets.water = &liveWater;
    targets.wind = &liveWind;
    source.weather.rebindTargets(targets);
    source.weather.setTransitionSeconds(0.0f);
    source.weather.setSeason(weather::Season::Winter);
    source.weather.setPreset(weather::Preset::Storm);
    source.weather.setTimeOfDay(weather::TimeOfDay::Night);
    source.weather.snowSettings().amount = 0.42f;
    source.weather.snowSettings().color = glm::vec3(0.91f, 0.92f, 0.95f);

    std::stringstream stream(std::ios::in | std::ios::out | std::ios::binary);
    source.save(stream);
    SceneEnvironment restored;
    stream.seekg(0);
    check(restored.load(stream), "scene environment saves and loads");
    check(restored.initialized, "scene environment initialized flag round-trips");
    check(near(restored.sky.horizonColor, source.sky.horizonColor),
          "scene environment sky block round-trips");
    check(near(restored.sky.zenithColor, source.sky.zenithColor),
          "scene environment sky zenith round-trips");
    check(near(restored.clouds.lowCoverage, source.clouds.lowCoverage),
          "scene environment cloud block round-trips");
    check(near(restored.atmosphere.density, source.atmosphere.density),
          "scene environment atmosphere block round-trips");
    check(restored.water.size() == 2, "scene environment water layer count round-trips");
    check(near(restored.water[0].waterColor, source.water[0].waterColor),
          "scene environment water layer round-trips");
    check(near(restored.water[1].reflectionStrength, source.water[1].reflectionStrength),
          "scene environment water reflection round-trips");
    check(near(restored.wind.fbmAmplitude, source.wind.fbmAmplitude),
          "scene environment wind block round-trips");
    check(!restored.wind.enabled, "scene environment wind enabled flag round-trips");
    check(restored.weather.season() == weather::Season::Winter,
          "scene weather season round-trips");
    check(restored.weather.preset() == weather::Preset::Storm,
          "scene weather preset round-trips");
    check(restored.weather.timeOfDay() == weather::TimeOfDay::Night,
          "scene weather time of day round-trips");
    check(near(restored.weather.snowSettings().amount, 0.42f),
          "scene weather snow round-trips");
    check(near(restored.weather.snowSettings().color,
               glm::vec3(0.91f, 0.92f, 0.95f)),
          "scene weather snow colour round-trips");
    check(near(restored.weather.seasonState(weather::Season::Winter).sunColor,
               source.weather.seasonState(weather::Season::Winter).sunColor),
          "scene weather season palette round-trips");

    // A truncated weather block is rejected and leaves the live document alone.
    std::string bytes = stream.str();
    bytes.resize(bytes.size() / 2);
    std::stringstream truncated(bytes, std::ios::in | std::ios::binary);
    SceneEnvironment kept;
    kept.sky.horizonColor = glm::vec3(0.12f, 0.34f, 0.56f);
    SceneEnvironment keptBefore = kept;
    check(!kept.load(truncated), "truncated scene weather is rejected");
    check(near(kept.sky.horizonColor, keptBefore.sky.horizonColor),
          "rejected weather load keeps the current document");
}

} // namespace

int main() {
    testCollectionBasics();
    testDuplicate();
    testIsolation();
    testSerializationRoundTrip();
    testGpuPacking();
    testScenePresets();
    testSceneEnvironments();
    testEnvironmentSerialization();

    std::cout << checks << " checks, " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}
