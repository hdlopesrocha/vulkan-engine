#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/lighting/DirectionalLight.hpp"
#include "src/world/lighting/LightCollection.hpp"
#include "src/world/lighting/PointLight.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/world/trees/TreeLightEmitter.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/scenes/SceneEnvironment.hpp"
#include "src/world/scenes/SceneLightPresets.hpp"
#include "src/world/scenes/SceneType.hpp"
#include "src/render/gpu/ubo/LightingUpload.hpp"
#include "src/render/gpu/ubo/PointLightUniform.hpp"
#include "src/world/weather/AtmosphericSdfSettings.hpp"
#include "src/world/weather/AuroraSettings.hpp"
#include "src/world/weather/DustSettings.hpp"
#include "src/world/weather/WeatherSeason.hpp"
#include "src/world/weather/WeatherSystem.hpp"
#include "src/world/weather/MoonRuntime.hpp"
#include "src/world/weather/MoonPreset.hpp"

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

    const AtmosphericSdfSettings sdfDefaults;
    check(!sdfDefaults.enabled &&
              sdfDefaults.surfaceMode == AtmosphericSdfSurfaceMode::Solid &&
              sdfDefaults.brushIndex == 0,
          "atmospheric SDF defaults stay solid/off with brush index 0");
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
        scene::kMadeiraType,       scene::kDesertType,
        scene::kTestType,          scene::kMusicType,
        scene::kPatternTestType,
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

void testAuroraSettings() {
    const AuroraSettings defaults;
    check(!defaults.enabled, "aurora defaults to disabled");
    check(defaults.type == AuroraType::Ifs, "aurora defaults to IFS type");
    check(near(defaults.intensity, 1.0f), "aurora default intensity");
    check(near(defaults.speed, 1.0f), "aurora default speed");
    check(near(defaults.coverage, 0.65f), "aurora default coverage");
    check(near(defaults.height, 0.75f), "aurora default height");
    check(near(defaults.twist, 0.4f), "aurora default twist");
    check(defaults.iterations == 32, "aurora default iterations");
    check(near(defaults.glow, 0.35f), "aurora default glow");
    check(near(defaults.colorLow, glm::vec3(0.16f, 1.0f, 0.45f)),
          "aurora default low colour");
    check(near(defaults.colorHigh, glm::vec3(0.45f, 0.25f, 0.95f)),
          "aurora default high colour");

    AuroraSettings off = defaults;
    AuroraSettings on = defaults;
    on.enabled = true;
    on.type = AuroraType::PlasmaVortex;
    on.intensity = 2.0f;
    on.speed = 3.0f;
    on.coverage = 0.25f;
    on.height = 0.5f;
    on.twist = 1.2f;
    on.iterations = 40;
    on.glow = 0.9f;
    on.colorLow = glm::vec3(0.0f, 0.5f, 1.0f);
    on.colorHigh = glm::vec3(1.0f, 0.0f, 0.5f);

    const AuroraSettings early = weather::lerpAurora(off, on, 0.25f);
    const AuroraSettings mid = weather::lerpAurora(off, on, 0.5f);
    const AuroraSettings late = weather::lerpAurora(off, on, 0.75f);
    check(!early.enabled, "aurora flag stays off before halfway");
    check(mid.enabled, "aurora flag switches on at halfway");
    check(late.enabled, "aurora flag stays on after halfway");
    check(early.type == AuroraType::Ifs &&
              mid.type == AuroraType::PlasmaVortex &&
              late.type == AuroraType::PlasmaVortex,
          "aurora type switches at halfway");
    check(near(mid.intensity, 1.5f), "aurora intensity blends");
    check(near(mid.speed, 2.0f), "aurora speed blends");
    check(near(mid.coverage, 0.45f), "aurora coverage blends");
    check(near(mid.height, 0.625f), "aurora height blends");
    check(near(mid.twist, 0.8f), "aurora twist blends");
    check(near(mid.glow, 0.625f), "aurora glow blends");
    check(mid.iterations == 36, "aurora iterations blend and round");
    check(near(mid.colorLow, glm::vec3(0.08f, 0.75f, 0.725f)),
          "aurora low colour blends");
    check(near(mid.colorHigh, glm::vec3(0.725f, 0.125f, 0.725f)),
          "aurora high colour blends");

    // Iterations are an authored integer: a blend rounds and never leaves
    // 8..48, even when a hand-edited palette is out of range.
    AuroraSettings lowIt = defaults;
    lowIt.iterations = 8;
    AuroraSettings highIt = defaults;
    highIt.iterations = 48;
    check(weather::lerpAurora(lowIt, highIt, 0.0f).iterations == 8,
          "aurora iteration blend starts at the low bound");
    check(weather::lerpAurora(lowIt, highIt, 0.5f).iterations == 28,
          "aurora iteration blend hits the midpoint");
    check(weather::lerpAurora(lowIt, highIt, 1.0f).iterations == 48,
          "aurora iteration blend ends at the high bound");
    AuroraSettings oddIt = defaults;
    oddIt.iterations = 9;
    check(weather::lerpAurora(lowIt, oddIt, 0.5f).iterations == 9,
          "aurora iterations round half away from zero");
    AuroraSettings wild = defaults;
    wild.iterations = 100;
    check(weather::lerpAurora(wild, wild, 1.0f).iterations == 48,
          "aurora iterations clamp to 48");
    wild.iterations = 1;
    check(weather::lerpAurora(wild, wild, 0.0f).iterations == 8,
          "aurora iterations clamp to 8");
    AuroraSettings badType = defaults;
    badType.type = static_cast<AuroraType>(99);
    check(weather::lerpAurora(badType, badType, 0.0f).type ==
              static_cast<AuroraType>(kAuroraTypeCount - 1),
          "aurora type clamps to the last valid type");
}

void testAuroraWeatherSystem() {
    lighting::LightCollection lights;
    lights.addDirectional("Sun", glm::vec3(0.0f, -1.0f, 0.0f),
                          glm::vec3(1.0f), 1.0f);
    SkySettings sky;
    CloudSettings clouds;
    AtmosphereSettings atmosphere;
    std::vector<WaterSettings> water(1);
    weather::WindSettings wind;

    weather::WeatherSystem system;
    weather::WeatherSystem::Targets targets;
    targets.lights = &lights;
    targets.sky = &sky;
    targets.clouds = &clouds;
    targets.atmosphere = &atmosphere;
    targets.water = &water;
    targets.wind = &wind;
    system.rebindTargets(targets);
    system.setTransitionSeconds(0.0f);

    const weather::State winter =
        weather::builtInSeasonState(weather::Season::Winter);
    const weather::State summer =
        weather::builtInSeasonState(weather::Season::Summer);
    check(winter.aurora.enabled, "winter palette enables the aurora");
    check(near(winter.aurora.intensity, 1.0f), "winter palette aurora intensity");
    check(!summer.aurora.enabled, "summer palette leaves the aurora disabled");
    check(near(summer.aurora.intensity, 1.0f),
          "summer palette keeps the default aurora intensity");

    check(!sky.aurora.enabled, "summer default leaves the live aurora off");
    system.setSeason(weather::Season::Winter);
    check(sky.aurora.enabled, "winter season enables the live aurora");
    check(near(sky.aurora.intensity,
               system.seasonState(weather::Season::Winter).aurora.intensity),
          "live aurora intensity matches the winter palette");

    // Live palette edits preview immediately through notifySeasonEdited().
    system.activeSeasonState().aurora.intensity = 0.6f;
    system.notifySeasonEdited();
    check(near(sky.aurora.intensity, 0.6f),
          "edited season aurora intensity reaches the live sky");
    system.activeSeasonState().aurora.enabled = false;
    system.notifySeasonEdited();
    check(!sky.aurora.enabled,
          "edited season aurora enable reaches the live sky");
    system.activeSeasonState().aurora.enabled = true;
    system.activeSeasonState().aurora.intensity = 1.0f;
    system.activeSeasonState().aurora.type = AuroraType::RidgedNoise;
    system.notifySeasonEdited();
    check(sky.aurora.type == AuroraType::RidgedNoise,
          "edited season aurora type reaches the live sky");

    // Weather dims the aurora radiance with the star visibility and never
    // toggles the authored enable.
    system.setPreset(weather::Preset::Clear);
    const float clearIntensity = sky.aurora.intensity;
    system.setPreset(weather::Preset::Storm);
    const float stormIntensity = sky.aurora.intensity;
    check(clearIntensity > 0.0f, "clear weather keeps the aurora lit");
    check(stormIntensity < clearIntensity, "storm dims the aurora below clear");
    check(sky.aurora.enabled, "presets never toggle the aurora enable");

    // The live write sanitises hand-edited palette values.
    system.activeSeasonState().aurora.intensity = -2.0f;
    system.activeSeasonState().aurora.iterations = 100;
    system.activeSeasonState().aurora.coverage = 2.0f;
    system.activeSeasonState().aurora.height = 0.0f;
    system.activeSeasonState().aurora.glow = -1.0f;
    system.notifySeasonEdited();
    check(near(sky.aurora.intensity, 0.0f),
          "live aurora intensity is clamped to zero");
    check(sky.aurora.iterations == 48, "live aurora iterations clamp to 48");
    check(near(sky.aurora.coverage, 1.0f), "live aurora coverage clamps to one");
    check(near(sky.aurora.height, 0.05f),
          "live aurora height clamps to the floor");
    check(near(sky.aurora.glow, 0.0f), "live aurora glow clamps to zero");

    system.activeSeasonState().aurora.type = AuroraType::RidgedNoise;
    system.notifySeasonEdited();
    struct ScopedEnv {
        std::string name;
        bool had = false;
        std::string value;
        ScopedEnv(const char* n, const char* v) : name(n) {
            if (const char* old = std::getenv(n)) {
                had = true;
                value = old;
            }
            setenv(n, v, 1);
        }
        ~ScopedEnv() {
            if (had) setenv(name.c_str(), value.c_str(), 1);
            else unsetenv(name.c_str());
        }
    };
    {
        ScopedEnv typeEnv("VULKAN_AURORA_TYPE", "vortex");
        system.applyEnvOverrides();
        check(sky.aurora.type == AuroraType::PlasmaVortex,
              "VULKAN_AURORA_TYPE selects the live aurora type by name");
    }
    {
        ScopedEnv typeEnv("VULKAN_AURORA_TYPE", "4");
        system.applyEnvOverrides();
        check(sky.aurora.type == AuroraType::VerticalVolumetric,
              "VULKAN_AURORA_TYPE accepts a numeric aurora type id");
    }

    // The Aurora tab's live edit path mirrors its block into the active season
    // palette (drawAuroraTab in WeatherTabs.cpp) before any time/weather
    // transition. Selecting Night afterwards must keep the enabled flag and
    // selected type instead of reverting to the Summer palette defaults.
    system.setSeason(weather::Season::Summer);
    system.setPreset(weather::Preset::PartlyCloudy);
    system.setTimeOfDay(weather::TimeOfDay::Afternoon);
    check(!sky.aurora.enabled,
          "summer afternoon leaves the live aurora disabled");
    sky.aurora.enabled = true;
    sky.aurora.type = AuroraType::RidgedNoise;
    system.activeSeasonState().aurora = sky.aurora;
    system.notifySeasonEdited();
    system.setTimeOfDay(weather::TimeOfDay::Night);
    check(sky.aurora.enabled,
          "live aurora enable survives a time-of-day change via palette sync");
    check(sky.aurora.type == AuroraType::RidgedNoise,
          "live aurora type survives a time-of-day change via palette sync");
}

void testDustSettings() {
    const weather::DustSettings defaults;
    check(!defaults.enabled, "dust defaults to disabled");
    check(near(defaults.density, 0.35f), "dust default density");
    check(near(defaults.coverage, 0.5f), "dust default coverage");
    check(near(defaults.height, 45.0f), "dust default height");
    check(near(defaults.baseHeight, 0.0f), "dust default base height");
    check(near(defaults.noiseScale, 0.018f), "dust default noise scale");
    check(defaults.octaves == 3, "dust default octaves");
    check(near(defaults.turbulence, 0.55f), "dust default turbulence");
    check(near(defaults.domainWarp, 0.65f), "dust default domain warp");
    check(near(defaults.windResponse, 1.0f), "dust default wind response");
    check(near(defaults.speed, 1.0f), "dust default speed");
    check(defaults.steps == 20, "dust default steps");
    check(near(defaults.maxDistance, 350.0f), "dust default max distance");
    check(near(defaults.brightness, 1.0f), "dust default brightness");
    check(near(defaults.color, glm::vec3(0.72f, 0.62f, 0.46f)),
          "dust default colour");

    weather::DustSettings off = defaults;
    weather::DustSettings on = defaults;
    on.enabled = true;
    on.density = 0.8f;
    on.coverage = 0.2f;
    on.height = 80.0f;
    on.baseHeight = 12.5f;
    on.noiseScale = 0.03f;
    on.octaves = 5;
    on.turbulence = 0.9f;
    on.domainWarp = 1.5f;
    on.windResponse = 2.5f;
    on.speed = 0.5f;
    on.steps = 40;
    on.maxDistance = 500.0f;
    on.brightness = 1.8f;
    on.color = glm::vec3(0.2f, 0.4f, 0.6f);

    const weather::DustSettings early = weather::lerpDust(off, on, 0.25f);
    const weather::DustSettings mid = weather::lerpDust(off, on, 0.5f);
    const weather::DustSettings late = weather::lerpDust(off, on, 0.75f);
    check(!early.enabled, "dust flag stays off before halfway");
    check(mid.enabled, "dust flag switches on at halfway");
    check(late.enabled, "dust flag stays on after halfway");
    check(near(mid.density, 0.575f), "dust density blends");
    check(near(mid.coverage, 0.35f), "dust coverage blends");
    check(near(mid.height, 62.5f), "dust height blends");
    check(near(mid.baseHeight, 6.25f), "dust base height blends");
    check(near(mid.noiseScale, 0.024f), "dust noise scale blends");
    check(mid.octaves == 4, "dust octaves blend and round");
    check(near(mid.turbulence, 0.725f), "dust turbulence blends");
    check(near(mid.domainWarp, 1.075f), "dust domain warp blends");
    check(near(mid.windResponse, 1.75f), "dust wind response blends");
    check(near(mid.speed, 0.75f), "dust speed blends");
    check(mid.steps == 30, "dust steps blend and round");
    check(near(mid.maxDistance, 425.0f), "dust max distance blends");
    check(near(mid.brightness, 1.4f), "dust brightness blends");
    check(near(mid.color, glm::vec3(0.46f, 0.51f, 0.53f)),
          "dust colour blends");

    // Integer fields clamp to the authored ranges even when out of range.
    weather::DustSettings wild = defaults;
    wild.octaves = 100;
    wild.steps = 200;
    check(weather::lerpDust(wild, wild, 0.0f).octaves == 6,
          "dust octaves clamp to 6");
    check(weather::lerpDust(wild, wild, 0.0f).steps == 64,
          "dust steps clamp to 64");
    wild.octaves = -4;
    wild.steps = 1;
    check(weather::lerpDust(wild, wild, 0.0f).octaves == 1,
          "dust octaves clamp to 1");
    check(weather::lerpDust(wild, wild, 0.0f).steps == 8,
          "dust steps clamp to 8");
}

void testDustWeatherSystem() {
    lighting::LightCollection lights;
    lights.addDirectional("Sun", glm::vec3(0.0f, -1.0f, 0.0f),
                          glm::vec3(1.0f), 1.0f);
    SkySettings sky;
    CloudSettings clouds;
    AtmosphereSettings atmosphere;
    std::vector<WaterSettings> water(1);
    weather::WindSettings wind;

    weather::WeatherSystem system;
    weather::WeatherSystem::Targets targets;
    targets.lights = &lights;
    targets.sky = &sky;
    targets.clouds = &clouds;
    targets.atmosphere = &atmosphere;
    targets.water = &water;
    targets.wind = &wind;
    system.rebindTargets(targets);
    system.setTransitionSeconds(0.0f);

    for (int i = 0; i < weather::kSeasonCount; ++i) {
        const weather::State season = weather::builtInSeasonState(
            static_cast<weather::Season>(i));
        check(!season.dust.enabled,
              "built-in season palettes leave dust disabled");
    }
    check(!system.dustSettings().enabled,
          "default season leaves the live dust block off");
    check(near(system.dustSettings().density, 0.35f),
          "default season keeps the authored dust density");

    // Temperate presets leave dust disabled: dust is owned by dry climate
    // palettes and DustStorm events, not forced on by every storm/fog.
    system.setPreset(weather::Preset::Storm);
    check(!system.dustSettings().enabled,
          "storm no longer forces a ground dust slab on temperate scenes");
    check(system.dustSettings().density > 0.35f,
          "storm keeps its dust density multiplier for dry climates");
    const float stormDensity = system.dustSettings().density;
    system.setPreset(weather::Preset::Fog);
    check(!system.dustSettings().enabled,
          "fog does not force the live dust block");
    check(system.dustSettings().density <= stormDensity,
          "fog density does not exceed storm");
    system.setPreset(weather::Preset::Clear);
    check(!system.dustSettings().enabled,
          "clear leaves the live dust block disabled");
    check(system.dustSettings().density < 0.35f,
          "clear thins the dust density");

    // Live palette edits preview immediately and are sanitised on write.
    system.activeSeasonState().dust.enabled = true;
    system.activeSeasonState().dust.density = -1.0f;
    system.activeSeasonState().dust.coverage = 3.0f;
    system.activeSeasonState().dust.height = 0.0f;
    system.activeSeasonState().dust.noiseScale = 0.0f;
    system.activeSeasonState().dust.octaves = 100;
    system.activeSeasonState().dust.turbulence = -2.0f;
    system.activeSeasonState().dust.domainWarp = 9.0f;
    system.activeSeasonState().dust.windResponse = -1.0f;
    system.activeSeasonState().dust.speed = 20.0f;
    system.activeSeasonState().dust.steps = 100;
    system.activeSeasonState().dust.maxDistance = 0.0f;
    system.activeSeasonState().dust.brightness = -1.0f;
    system.activeSeasonState().dust.color = glm::vec3(-1.0f, 0.5f, 2.0f);
    system.notifySeasonEdited();
    check(system.dustSettings().enabled,
          "edited season dust enable reaches the live block");
    check(near(system.dustSettings().density, 0.0f),
          "live dust density clamps to zero");
    check(near(system.dustSettings().coverage, 1.0f),
          "live dust coverage clamps to one");
    check(near(system.dustSettings().height, 0.1f),
          "live dust height clamps to the floor");
    check(near(system.dustSettings().noiseScale, 1.0e-5f),
          "live dust noise scale clamps to the floor");
    check(system.dustSettings().octaves == 6,
          "live dust octaves clamp to 6");
    check(near(system.dustSettings().turbulence, 0.0f),
          "live dust turbulence clamps to zero");
    check(near(system.dustSettings().domainWarp, 4.0f),
          "live dust domain warp clamps to 4");
    check(near(system.dustSettings().windResponse, 0.0f),
          "live dust wind response clamps to zero");
    check(near(system.dustSettings().speed, 5.0f),
          "live dust speed clamps to 5");
    check(system.dustSettings().steps == 64,
          "live dust steps clamp to 64");
    check(near(system.dustSettings().maxDistance, 1.0f),
          "live dust max distance clamps to 1 m");
    check(near(system.dustSettings().brightness, 0.0f),
          "live dust brightness clamps to zero");
    check(near(system.dustSettings().color, glm::vec3(0.0f, 0.5f, 2.0f)),
          "live dust colour clamps to non-negative");

    // Save/load version 3 round-trips the live dust block and sanitises a
    // hand-edited out-of-range value on load.
    system.dustSettings().enabled = true;
    system.dustSettings().density = 0.77f;
    system.dustSettings().coverage = 0.33f;
    system.dustSettings().height = 62.0f;
    system.dustSettings().baseHeight = 12.5f;
    system.dustSettings().noiseScale = 0.025f;
    system.dustSettings().octaves = 5;
    system.dustSettings().turbulence = 0.72f;
    system.dustSettings().domainWarp = 1.25f;
    system.dustSettings().windResponse = 1.75f;
    system.dustSettings().speed = 0.4f;
    system.dustSettings().steps = 28;
    system.dustSettings().maxDistance = 420.0f;
    system.dustSettings().brightness = 1.3f;
    system.dustSettings().color = glm::vec3(0.5f, 0.45f, 0.4f);
    std::stringstream dustStream(std::ios::in | std::ios::out |
                                 std::ios::binary);
    system.save(dustStream);
    weather::WeatherSystem restoredDust;
    dustStream.seekg(0);
    check(restoredDust.load(dustStream), "weather dust state saves and loads");
    check(restoredDust.dustSettings().enabled, "weather dust enable round-trips");
    check(near(restoredDust.dustSettings().density, 0.77f) &&
              near(restoredDust.dustSettings().coverage, 0.33f) &&
              near(restoredDust.dustSettings().height, 62.0f) &&
              near(restoredDust.dustSettings().baseHeight, 12.5f),
          "weather dust shape round-trips");
    check(near(restoredDust.dustSettings().noiseScale, 0.025f) &&
              restoredDust.dustSettings().octaves == 5 &&
              near(restoredDust.dustSettings().turbulence, 0.72f),
          "weather dust noise round-trips");
    check(near(restoredDust.dustSettings().domainWarp, 1.25f) &&
              near(restoredDust.dustSettings().windResponse, 1.75f) &&
              near(restoredDust.dustSettings().speed, 0.4f),
          "weather dust motion round-trips");
    check(restoredDust.dustSettings().steps == 28 &&
              near(restoredDust.dustSettings().maxDistance, 420.0f) &&
              near(restoredDust.dustSettings().brightness, 1.3f) &&
              near(restoredDust.dustSettings().color,
                   glm::vec3(0.5f, 0.45f, 0.4f)),
          "weather dust appearance round-trips");

    system.dustSettings().steps = 200;
    system.dustSettings().density = -2.0f;
    std::stringstream wildStream(std::ios::in | std::ios::out |
                                 std::ios::binary);
    system.save(wildStream);
    weather::WeatherSystem sanitized;
    wildStream.seekg(0);
    check(sanitized.load(wildStream),
          "weather dust state with out-of-range values loads");
    check(sanitized.dustSettings().steps == 64 &&
              near(sanitized.dustSettings().density, 0.0f),
          "loaded weather dust values are sanitised");

    // Headless VULKAN_DUST* overrides write the live block.
    struct ScopedEnv {
        std::string name;
        bool had = false;
        std::string value;
        ScopedEnv(const char* n, const char* v) : name(n) {
            if (const char* old = std::getenv(n)) {
                had = true;
                value = old;
            }
            setenv(n, v, 1);
        }
        ~ScopedEnv() {
            if (had) setenv(name.c_str(), value.c_str(), 1);
            else unsetenv(name.c_str());
        }
    };
    {
        ScopedEnv dustEnv("VULKAN_DUST", "1");
        {
            ScopedEnv densityEnv("VULKAN_DUST_DENSITY", "0.61");
            system.applyEnvOverrides();
            check(system.dustSettings().enabled,
                  "VULKAN_DUST enables the live dust block");
            check(near(system.dustSettings().density, 0.61f),
                  "VULKAN_DUST_DENSITY sets the live density");
        }
        system.dustSettings().density = 0.0f;
        system.applyEnvOverrides();
        check(near(system.dustSettings().density, 0.35f),
              "VULKAN_DUST lifts a zero density to the authored baseline");
    }
}

void testTreeLightEmitter() {
    const tree::TreeParameters defaults;
    check(!defaults.emitLight, "tree emitter defaults to disabled");
    check(near(defaults.lightColor, glm::vec3(1.0f, 0.78f, 0.45f)),
          "tree light default colour");
    check(near(defaults.lightIntensity, 400.0f), "tree light default intensity");
    check(near(defaults.lightRange, 500.0f), "tree light default range");
    check(near(defaults.lightGlow, 1.0f), "tree light default glow");

    // Light fields do not affect geometry equality, while the full value
    // comparison still sees them so scene/tab snapshots detect light edits.
    tree::TreeParameters lit = defaults;
    lit.emitLight = true;
    lit.lightColor = glm::vec3(0.2f, 0.4f, 0.6f);
    lit.lightIntensity = 123.0f;
    lit.lightRange = 456.0f;
    lit.lightGlow = 0.7f;
    check(defaults.sameGeometry(lit) && lit.sameGeometry(defaults),
          "light-only edits keep geometry equal");
    check(defaults.sameMaterial(lit) && lit.sameMaterial(defaults),
          "light-only edits keep material equal");
    check(!defaults.sameLight(lit) && !lit.sameLight(defaults),
          "light-only edits change sameLight");
    check(!(defaults == lit), "default equality detects light differences");

    tree::TreeParameters barkOnly = defaults;
    barkOnly.barkRoughness = defaults.barkRoughness + 0.1f;
    check(defaults.sameGeometry(barkOnly) && barkOnly.sameGeometry(defaults),
          "bark appearance edit keeps geometry equal");
    check(!defaults.sameMaterial(barkOnly) && !barkOnly.sameMaterial(defaults),
          "bark appearance edit changes sameMaterial");
    check(defaults.sameLight(barkOnly), "bark appearance edit keeps light equal");

    tree::TreeParameters foliagePalette = defaults;
    foliagePalette.foliage.primaryColor = glm::vec3(0.7f, 0.2f, 0.1f);
    check(defaults.sameGeometry(foliagePalette) &&
              defaults.sameLight(foliagePalette),
          "foliage palette edit keeps geometry and light equal");
    check(!defaults.sameMaterial(foliagePalette),
          "foliage palette edit changes sameMaterial");

    tree::TreeParameters otherSeed = defaults;
    otherSeed.seed = defaults.seed + 1;
    check(!defaults.sameGeometry(otherSeed),
          "seed change breaks geometry equality");
    tree::TreeParameters otherCrown = defaults;
    otherCrown.crownRadiusXZ += 0.1f;
    check(!defaults.sameGeometry(otherCrown),
          "crown change breaks geometry equality");
    check(defaults.sameGeometry(tree::TreeParameters{}),
          "identical tree parameters share geometry");

    // Disabled emitter: no light contribution.
    const Transformation model(glm::vec3(64.0f),
                               glm::vec3(0.0f, -64.0f, 0.0f),
                               0.0f, 0.0f, 0.0f);
    const TreeLightEmitter off = treeLightEmitter(defaults, model);
    check(!off.enabled, "disabled tree parameters produce a disabled emitter");
    check(near(off.position, glm::vec3(0.0f)), "disabled emitter position is zero");
    check(near(off.intensity, 0.0f), "disabled emitter intensity is zero");
    check(near(off.glow, 0.0f), "disabled emitter glow is zero");
    check(near(off.glowRadius, 0.0f), "disabled emitter glow radius is zero");

    // Enabled emitter: crown centre and glow radius follow the model transform.
    const TreeLightEmitter on = treeLightEmitter(lit, model);
    check(on.enabled, "emitLight enables the tree emitter");
    const float expectedCrownY = -64.0f + 64.0f * defaults.crownCenterY;
    check(near(on.position, glm::vec3(0.0f, expectedCrownY, 0.0f), 1.0e-3f),
          "tree emitter position sits at the scaled crown centre");
    check(on.glowRadius > 0.0f, "tree emitter glow radius is positive");
    const float expectedGlowRadius =
        std::max(defaults.crownRadiusXZ, defaults.crownRadiusY) * 64.0f * 0.8f;
    check(near(on.glowRadius, expectedGlowRadius, 1.0e-2f),
          "tree emitter glow radius derives from the crown radius and scale");
    check(near(on.color, lit.lightColor), "tree emitter colour matches params");
    check(near(on.intensity, lit.lightIntensity),
          "tree emitter intensity matches params");
    check(near(on.range, lit.lightRange), "tree emitter range matches params");
    check(near(on.glow, lit.lightGlow), "tree emitter glow matches params");

    // Rotated, non-uniformly scaled model: local scaled crown centre is
    // (0, 1.3 * 20, 0) and a 90-degree roll about Z maps +Y to -X.
    const Transformation rotated(glm::vec3(10.0f, 20.0f, 30.0f),
                                 glm::vec3(5.0f, 6.0f, 7.0f),
                                 0.0f, 0.0f, 90.0f);
    const TreeLightEmitter rotatedEmitter =
        treeLightEmitter(lit, rotated);
    check(rotatedEmitter.enabled, "rotated model emitter stays enabled");
    check(near(rotatedEmitter.position,
               glm::vec3(-21.0f, 6.0f, 7.0f), 1.0e-3f),
          "tree emitter position follows rotation, scale and translation");
}

void testExtraPointLightUpload() {
    lighting::LightCollection lights;
    lights.addDirectional("Sun", glm::vec3(0.0f, -1.0f, 0.0f),
                          glm::vec3(1.0f), 1.0f);
    lights.addPoint("Lamp", glm::vec3(3.0f, 4.0f, 5.0f),
                    glm::vec3(1.0f, 0.5f, 0.25f), 10.0f,
                    glm::vec3(1.0f, 0.09f, 0.032f), 100.0f);

    UniformObject ubo;
    fillLightingUniform(ubo, lights, glm::vec3(10.0f, 20.0f, 30.0f),
                        glm::vec3(0.5f, 0.75f, 1.0f), 55.0f);
    check(ubo.lightCounts.x == 1u, "directional count unchanged by extra point");
    check(ubo.lightCounts.y == 2u, "extra point increments the point count");
    const PointLightUniform& extra = ubo.pointLights[1];
    check(near(glm::vec3(extra.positionRange),
               glm::vec3(10.0f, 20.0f, 30.0f)),
          "extra point position is packed");
    check(near(extra.positionRange.w, 55.0f), "extra point range is packed");
    check(near(glm::vec3(extra.colorShadow),
               glm::vec3(0.5f, 0.75f, 1.0f)),
          "extra point radiance is packed unpremultiplied");
    check(near(extra.colorShadow.w, 0.0f),
          "extra point never casts shadows");
    check(near(glm::vec3(extra.attenuation),
               glm::vec3(1.0f, 0.09f, 0.032f)),
          "extra point uses the default attenuation");
    check(near(extra.attenuation.w, 1.0f), "extra point is enabled");

    // Zero radiance means no light: the slot is not appended.
    fillLightingUniform(ubo, lights, glm::vec3(1.0f, 2.0f, 3.0f),
                        glm::vec3(0.0f), 99.0f);
    check(ubo.lightCounts.y == 1u,
          "zero-radiance extra point is not appended");

    // A full point array is never overflowed or overwritten by the extra.
    lighting::LightCollection full;
    for (uint32_t i = 0; i < kMaxPointLights; ++i) {
        full.addPoint("P" + std::to_string(i),
                      glm::vec3(static_cast<float>(i), 0.0f, 0.0f),
                      glm::vec3(1.0f), 1.0f);
    }
    UniformObject fullUbo;
    fillLightingUniform(fullUbo, full, glm::vec3(99.0f, 99.0f, 99.0f),
                        glm::vec3(1.0f, 0.0f, 0.0f), 10.0f);
    check(fullUbo.lightCounts.y == kMaxPointLights,
          "extra point respects the point light budget");
    check(near(glm::vec3(fullUbo.pointLights[kMaxPointLights - 1].positionRange),
               glm::vec3(static_cast<float>(kMaxPointLights - 1), 0.0f, 0.0f)),
          "full point array keeps its last slot intact");
}

void testAtmosphericSdfSettings() {
    const AtmosphericSdfSettings defaults;
    check(!defaults.enabled, "atmospheric sdf defaults to disabled");
    check(defaults.infiniteRepetition, "atmospheric sdf defaults to infinite repetition");
    check(defaults.sdfType == 1, "atmospheric sdf defaults to box");
    check(near(defaults.shapeScale, glm::vec3(6.0f, 6.0f, 6.0f)),
          "atmospheric sdf default scale");
    check(near(defaults.spacing, 64.0f), "atmospheric sdf default spacing");
    check(near(defaults.jitter, 0.25f), "atmospheric sdf default jitter");
    check(defaults.positionMode == 0, "atmospheric sdf defaults to Fibonacci positioning");
    check(near(defaults.fbmFrequency, 0.35f), "atmospheric sdf default FBM frequency");
    check(defaults.fbmOctaves == 4, "atmospheric sdf default FBM octaves");
    check(defaults.maskMode == AtmosphericSdfMaskMode::Disabled,
          "atmospheric sdf mask defaults to disabled");
    check(near(defaults.maskFrequency, 0.25f),
          "atmospheric sdf default mask frequency");
    check(defaults.maskOctaves == 4, "atmospheric sdf default mask octaves");
    check(near(defaults.maskThreshold, 0.45f),
          "atmospheric sdf default mask threshold");
    check(near(defaults.maskMinScale, 0.35f),
          "atmospheric sdf default mask min scale");
    check(!defaults.windDrivenPositions,
          "atmospheric sdf defaults wind-driven positions off");
    check(!defaults.organicRotation,
          "atmospheric sdf defaults organic rotation off");
    check(near(defaults.fadeStart, 120.0f), "atmospheric sdf default fade start");
    check(near(defaults.fadeEnd, 700.0f), "atmospheric sdf default fade end");
    check(near(defaults.maxDistance, 800.0f), "atmospheric sdf default max distance");
    check(defaults.steps == 64, "atmospheric sdf default steps");
    check(near(defaults.opacity, 1.0f), "atmospheric sdf default opacity");
    check(near(defaults.roughness, 0.65f), "atmospheric sdf default roughness");
    check(near(defaults.color, glm::vec3(0.78f, 0.88f, 1.0f)),
          "atmospheric sdf default colour");

    // boundRadius must stay strictly positive and conservative for every type.
    AtmosphericSdfSettings shape;
    shape.shapeScale = glm::vec3(2.0f, 3.0f, 4.0f);
    const float boxDiagonal = glm::length(shape.shapeScale);
    shape.sdfType = 1;
    check(shape.boundRadius() > boxDiagonal,
          "atmospheric sdf box bound encloses the diagonal");
    shape.sdfType = 0;
    check(shape.boundRadius() >= 4.0f,
          "atmospheric sdf sphere bound covers the largest scale");
    shape.shapeScale = glm::vec3(0.0f);
    check(shape.boundRadius() >= 0.01f,
          "atmospheric sdf degenerate shape keeps a positive bound");
}

void testMoonModelAndMoonlight() {
    MoonSettings base;
    base.autoOrbit = false;
    base.orbitPhaseDeg = 0.0f;
    base.azimuthDeg = 0.0f;
    base.elevationDeg = 45.0f;
    base.distanceVariationKm = 0.0f;
    AtmosphereSettings atmosphere;

    const glm::vec3 moonDir(0.0f, std::sin(glm::radians(45.0f)),
                            std::cos(glm::radians(45.0f)));
    // Full Moon: Sun opposite Moon (sunDirTo = -moonDir).
    weather::MoonRuntime full = weather::computeMoonRuntime(base, -moonDir, atmosphere);
    const float expectedDiameter = glm::degrees(
        2.0f * std::asin(kMoonRadiusKm / kMoonMeanDistanceKm));
    check(near(full.physicalAngularDiameterDeg, expectedDiameter, 1.0e-4f),
          "mean-distance physical angular diameter matches asin(R/d)");
    check(near(full.illuminatedFraction, 1.0f, 1.0e-4f),
          "full moon illuminated fraction is one");
    check(near(full.phaseFactor, 1.0f, 1.0e-3f),
          "full moon Lambert phase factor is one");
    check(full.moonlightEnabled && full.moonlightIntensity > 0.0f,
          "full moon generates Moonlight");

    // New Moon: Sun behind the Moon (same direction).
    weather::MoonRuntime dark = weather::computeMoonRuntime(base, moonDir, atmosphere);
    check(near(dark.illuminatedFraction, 0.0f, 1.0e-4f),
          "new moon illuminated fraction is zero");
    check(near(dark.phaseFactor, 0.0f, 1.0e-4f),
          "new moon phase factor is zero");
    check(!dark.moonlightEnabled && dark.moonlightIntensity <= 1.0e-6f,
          "new moon contributes negligible Moonlight");

    // Quarter: Sun perpendicular to Moon direction.
    const glm::vec3 perp = glm::normalize(glm::cross(moonDir, glm::vec3(0, 0, 1)));
    weather::MoonRuntime quarter = weather::computeMoonRuntime(base, perp, atmosphere);
    check(near(quarter.illuminatedFraction, 0.5f, 1.0e-4f),
          "quarter moon illuminated fraction is 0.5");
    check(near(quarter.phaseFactor, 1.0f / 3.14159265f, 2.0e-3f),
          "quarter moon Lambert phase is 1/pi");
    check(quarter.moonlightIntensity < full.moonlightIntensity * 0.5f,
          "quarter Moonlight is substantially weaker than full");

    MoonSettings linear = base;
    linear.moonlightPhaseIntensity = false;
    weather::MoonRuntime quarterLinear = weather::computeMoonRuntime(linear, perp, atmosphere);
    check(near(quarterLinear.phaseFactor, 0.5f, 1.0e-4f),
          "linear phase mode uses illuminated fraction");
    check(quarterLinear.moonlightIntensity > quarter.moonlightIntensity,
          "linear phase mode is brighter at quarter than Lambert curve");

    // Crescent (alpha = 120 degrees -> dot(m,s) = 0.5).
    const glm::vec3 crescentSun = glm::normalize(
        moonDir * 0.5f + glm::vec3(0.8660254f, 0.0f, 0.0f));
    weather::MoonRuntime crescent = weather::computeMoonRuntime(base, crescentSun, atmosphere);
    check(crescent.illuminatedFraction > 0.0f &&
          crescent.illuminatedFraction < 0.5f,
          "crescent illuminated fraction is between 0 and 0.5");
    check(crescent.moonlightIntensity > 0.0f &&
          crescent.moonlightIntensity < quarter.moonlightIntensity,
          "crescent Moonlight is weaker than quarter and non-zero");

    // Distance inverse-square variation.
    MoonSettings perigee = base;
    perigee.distanceVariationKm = 30000.0f;
    MoonSettings apogee = perigee;
    apogee.orbitPhaseDeg = 180.0f;
    weather::MoonRuntime rtPerigee = weather::computeMoonRuntime(perigee, -moonDir, atmosphere);
    weather::MoonRuntime rtApogee = weather::computeMoonRuntime(apogee, -moonDir, atmosphere);
    check(rtPerigee.currentDistanceKm < rtApogee.currentDistanceKm,
          "orbital eccentricity changes physical distance");
    check(rtPerigee.physicalAngularDiameterDeg >
              rtApogee.physicalAngularDiameterDeg,
          "perigee has larger physical angular diameter than apogee");
    check(rtPerigee.moonlightIntensity > rtApogee.moonlightIntensity,
          "perigee Moonlight irradiance is larger than apogee");

    // A frozen phase (autoOrbit false, or VULKAN_MOON_ORBIT_PHASE) still
    // positions the Moon around its orbit; autoOrbit only advances the phase.
    MoonSettings fixedPhase = base;
    fixedPhase.orbitPhaseDeg = 90.0f;
    weather::MoonRuntime rtFixedPhase =
        weather::computeMoonRuntime(fixedPhase, -moonDir, atmosphere);
    check(rtFixedPhase.physicalDirection.x > 0.5f,
          "frozen orbit phase still positions the Moon");

    // Moonlight must be independent of artistic Moon Illusion.
    MoonSettings noIllusion = base;
    noIllusion.elevationDeg = 2.0f;
    noIllusion.illusionEnabled = true;
    noIllusion.illusionMaxMagnification = 1.0f;
    MoonSettings strongIllusion = noIllusion;
    strongIllusion.illusionMaxMagnification = 1.6f;
    const glm::vec3 lowMoon(0.0f, std::sin(glm::radians(2.0f)),
                            std::cos(glm::radians(2.0f)));
    weather::MoonRuntime rtNoIllusion = weather::computeMoonRuntime(noIllusion, -lowMoon, atmosphere);
    weather::MoonRuntime rtStrongIllusion =
        weather::computeMoonRuntime(strongIllusion, -lowMoon, atmosphere);
    check(rtStrongIllusion.apparentAngularDiameterDeg >
              rtNoIllusion.apparentAngularDiameterDeg,
          "Moon Illusion increases apparent diameter");
    check(near(rtStrongIllusion.physicalAngularDiameterDeg,
               rtNoIllusion.physicalAngularDiameterDeg, 1.0e-5f),
          "Moon Illusion leaves physical diameter unchanged");
    check(near(rtStrongIllusion.moonlightColor, rtNoIllusion.moonlightColor,
               1.0e-6f) &&
              near(rtStrongIllusion.moonlightIntensity,
                   rtNoIllusion.moonlightIntensity, 1.0e-6f),
          "Moon Illusion never changes Moonlight radiance");

    // Earthshine is display-only and never a Moonlight source.
    MoonSettings earthshine = base;
    earthshine.earthshine = 0.2f;
    weather::MoonRuntime rtEarthshine = weather::computeMoonRuntime(earthshine, -moonDir, atmosphere);
    check(near(rtEarthshine.moonlightColor, full.moonlightColor, 1.0e-6f),
          "Earthshine does not change Moonlight");

    // User controls scale Moonlight; below horizon / disabled produce none.
    MoonSettings dimmer = base;
    dimmer.moonlightIntensity = 0.5f;
    weather::MoonRuntime rtDimmer = weather::computeMoonRuntime(dimmer, -moonDir, atmosphere);
    check(near(rtDimmer.moonlightIntensity, full.moonlightIntensity * 0.5f,
               1.0e-5f),
          "Moonlight intensity multiplier scales radiance");
    MoonSettings off = base;
    off.moonlightEnabled = false;
    check(!weather::computeMoonRuntime(off, -moonDir, atmosphere).moonlightEnabled,
          "disabled Moonlight produces no directional light");
    MoonSettings below = base;
    below.elevationDeg = -20.0f;
    check(!weather::computeMoonRuntime(below, -moonDir, atmosphere).moonlightEnabled,
          "below-horizon Moon produces no direct Moonlight");
    MoonSettings noAtmo = base;
    noAtmo.moonlightAtmosphericAttenuation = false;
    AtmosphereSettings denseAtmo;
    denseAtmo.density = 0.002f;
    denseAtmo.distanceDensity = 0.0002f;
    weather::MoonRuntime rtAttenuated = weather::computeMoonRuntime(base, -moonDir, denseAtmo);
    weather::MoonRuntime rtUnattenuated =
        weather::computeMoonRuntime(noAtmo, -moonDir, denseAtmo);
    check(rtAttenuated.moonlightIntensity < rtUnattenuated.moonlightIntensity,
          "atmospheric attenuation dims Moonlight");

    // Illusion curve target values and monotonicity.
    MoonSettings curve = base;
    curve.illusionEnabled = true;
    curve.illusionMaxMagnification = 1.35f;
    curve.illusionHorizonInfluence = 0.5f;
    curve.illusionCurve = 2.2f;
    auto magAt = [&](float elevationDeg) {
        MoonSettings m = curve;
        m.elevationDeg = elevationDeg;
        m.azimuthDeg = 0.0f;
        const float el = glm::radians(elevationDeg);
        const glm::vec3 d(0.0f, std::sin(el), std::cos(el));
        return weather::computeMoonRuntime(m, -d, atmosphere).apparentMagnification;
    };
    const float m90 = magAt(90.0f);
    const float m45 = magAt(45.0f);
    const float m20 = magAt(20.0f);
    const float m10 = magAt(10.0f);
    const float m3 = magAt(3.0f);
    const float m0 = magAt(0.0f);
    check(near(m90, 1.0f, 1.0e-4f) && near(m45, 1.0f, 1.0e-4f),
          "Moon Illusion is ~1x at zenith and 45 degrees");
    check(m20 > 1.04f && m20 < 1.12f,
          "Moon Illusion at 20 degrees is near the target range");
    check(m10 > 1.15f && m10 < 1.30f,
          "Moon Illusion at 10 degrees is near the target range");
    check(m3 > 1.25f && m3 <= 1.35f,
          "Moon Illusion at 3 degrees is near the target range");
    check(near(m0, 1.35f, 1.0e-4f),
          "Moon Illusion reaches the configured maximum at the horizon");
    check(m0 >= m3 && m3 >= m10 && m10 >= m20 && m20 >= m45,
          "Moon Illusion curve is monotonic toward the horizon");
    MoonSettings disabledIllusion = curve;
    disabledIllusion.illusionEnabled = false;
    disabledIllusion.elevationDeg = 0.0f;
    weather::MoonRuntime rtDisabledIllusion =
        weather::computeMoonRuntime(disabledIllusion, glm::vec3(0, -1, 0), atmosphere);
    check(near(rtDisabledIllusion.apparentMagnification, 1.0f, 1.0e-5f),
          "disabled Moon Illusion keeps physical apparent size");

    // Refraction, compression and extinction.
    MoonSettings low = base;
    low.elevationDeg = 0.5f;
    low.azimuthDeg = 0.0f;
    const glm::vec3 lowDir(0.0f, std::sin(glm::radians(0.5f)),
                           std::cos(glm::radians(0.5f)));
    weather::MoonRuntime rtLow = weather::computeMoonRuntime(low, glm::vec3(0, -1, 0), atmosphere);
    weather::MoonRuntime rtHigh = weather::computeMoonRuntime(base, glm::vec3(0, -1, 0), atmosphere);
    check(rtLow.refractionOffsetRad > 0.002f &&
          rtLow.refractionOffsetRad > rtHigh.refractionOffsetRad,
          "atmospheric refraction lifts the Moon strongest near horizon");
    check(rtLow.apparentElevationDeg > rtLow.elevationDeg,
          "apparent Moon elevation is lifted by refraction");
    check(rtLow.verticalCompression < 1.0f &&
          rtHigh.verticalCompression > 0.99f,
          "vertical compression flattens the low Moon disc only");
    check(rtLow.atmosphericTransmittanceLuma <
              rtHigh.atmosphericTransmittanceLuma,
          "horizon Moon suffers stronger atmospheric extinction");
    check(rtLow.atmosphericTransmittance.r >
              rtLow.atmosphericTransmittance.b,
          "horizon transmittance reddens the Moon");
    MoonSettings noRefraction = low;
    noRefraction.atmosphericRefraction = false;
    weather::MoonRuntime rtNoRefraction =
        weather::computeMoonRuntime(noRefraction, glm::vec3(0, -1, 0), atmosphere);
    check(rtNoRefraction.refractionOffsetRad == 0.0f &&
          rtNoRefraction.verticalCompression == 1.0f,
          "disabled atmospheric refraction leaves position/shape unchanged");
    AtmosphereSettings clearAtmo;
    clearAtmo.enabled = false;
    weather::MoonRuntime rtClear = weather::computeMoonRuntime(base, -moonDir, clearAtmo);
    check(near(rtClear.atmosphericTransmittance, glm::vec3(1.0f), 1.0e-5f),
          "atmosphere disabled gives unit lunar transmittance");

    // Sanitize and presets.
    MoonSettings messy = base;
    messy.illusionMaxMagnification = 3.0f;
    messy.illusionHorizonInfluence = -2.0f;
    messy.haloRadiusDeg = 100.0f;
    messy.moonlightColor = glm::vec3(-1.0f, 0.5f, 2.0f);
    messy.moonlightIntensity = 100.0f;
    const MoonSettings clean = weather::sanitizeMoon(messy);
    check(clean.illusionMaxMagnification == 1.6f &&
          clean.illusionHorizonInfluence == 0.0f &&
          clean.haloRadiusDeg == 15.0f &&
          clean.moonlightColor == glm::vec3(0.0f, 0.5f, 2.0f) &&
          clean.moonlightIntensity == 4.0f,
          "sanitizeMoon clamps new lunar fields");

    MoonSettings presetBase = base;
    presetBase.distanceKm = 401000.0f;
    presetBase.azimuthDeg = 77.0f;
    presetBase.elevationDeg = 33.0f;
    presetBase.brightness = 1.4f;
    presetBase.earthshine = 0.05f;
    presetBase.tint = glm::vec3(0.9f, 0.95f, 1.0f);
    presetBase.orbitSpeed = 7.0f;
    MoonSettings realistic = presetBase;
    weather::applyMoonPreset(realistic, weather::MoonPreset::Realistic);
    MoonSettings cinematic = presetBase;
    weather::applyMoonPreset(cinematic, weather::MoonPreset::Cinematic);
    MoonSettings exaggerated = presetBase;
    weather::applyMoonPreset(exaggerated, weather::MoonPreset::Exaggerated);
    check(realistic.illusionMaxMagnification == 1.0f &&
          cinematic.illusionMaxMagnification == 1.35f &&
          exaggerated.illusionMaxMagnification == 1.6f,
          "Moon presets set their documented magnification targets");
    check(cinematic.haloIntensity > realistic.haloIntensity &&
          exaggerated.haloIntensity > cinematic.haloIntensity,
          "Moon presets increase halo prominence progressively");
    check(cinematic.moonlightIntensity > realistic.moonlightIntensity &&
          exaggerated.moonlightIntensity > cinematic.moonlightIntensity,
          "Moon presets increase Moonlight intensity progressively");
    check(near(exaggerated.distanceKm, presetBase.distanceKm) &&
              near(exaggerated.azimuthDeg, presetBase.azimuthDeg) &&
              near(exaggerated.elevationDeg, presetBase.elevationDeg) &&
              near(exaggerated.brightness, presetBase.brightness) &&
              near(exaggerated.earthshine, presetBase.earthshine) &&
              near(exaggerated.tint, presetBase.tint) &&
              near(exaggerated.orbitSpeed, presetBase.orbitSpeed),
          "Moon presets never modify physical/orbit/brightness fields");

    // Weather transition blending of the new fields.
    MoonSettings moonTo = base;
    moonTo.illusionMaxMagnification = 1.6f;
    moonTo.haloIntensity = 0.8f;
    moonTo.moonlightIntensity = 2.0f;
    const MoonSettings blended =
        weather::lerpMoon(noIllusion, moonTo, 0.5f);
    check(blended.illusionMaxMagnification > noIllusion.illusionMaxMagnification &&
          blended.illusionMaxMagnification < moonTo.illusionMaxMagnification,
          "lerpMoon blends Moon Illusion magnification");
    check(near(blended.haloIntensity,
               (noIllusion.haloIntensity + moonTo.haloIntensity) * 0.5f,
               1.0e-5f),
          "lerpMoon blends halo intensity");
    check(near(blended.moonlightIntensity,
               (noIllusion.moonlightIntensity + moonTo.moonlightIntensity) * 0.5f,
               1.0e-5f),
          "lerpMoon blends Moonlight intensity");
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
    source.sky.aurora.enabled = true;
    source.sky.aurora.type = AuroraType::PlasmaVortex;
    source.sky.aurora.intensity = 0.8f;
    source.sky.aurora.speed = 1.4f;
    source.sky.aurora.coverage = 0.42f;
    source.sky.aurora.height = 0.66f;
    source.sky.aurora.twist = 1.1f;
    source.sky.aurora.iterations = 24;
    source.sky.aurora.glow = 0.5f;
    source.sky.aurora.colorLow = glm::vec3(0.1f, 0.9f, 0.4f);
    source.sky.aurora.colorHigh = glm::vec3(0.5f, 0.2f, 0.9f);
    source.sky.moon.illusionEnabled = true;
    source.sky.moon.illusionMaxMagnification = 1.47f;
    source.sky.moon.illusionHorizonInfluence = 0.72f;
    source.sky.moon.illusionCurve = 3.1f;
    source.sky.moon.atmosphericRefraction = false;
    source.sky.moon.atmosphericCompression = 0.43f;
    source.sky.moon.haloEnabled = false;
    source.sky.moon.haloIntensity = 0.67f;
    source.sky.moon.haloRadiusDeg = 6.5f;
    source.sky.moon.moonlightEnabled = true;
    source.sky.moon.moonlightIntensity = 1.83f;
    source.sky.moon.moonlightColor = glm::vec3(0.7f, 0.8f, 0.95f);
    source.sky.moon.moonlightPhaseIntensity = false;
    source.sky.moon.moonlightAtmosphericAttenuation = false;
    source.sky.moon.moonlightShadows = false;
    source.sky.moon.moonlightShadowSoftness = 27.5f;
    AtmosphericSdfSettings& sdf = source.atmosphere.atmosphericSdf;
    sdf.enabled = true;
    sdf.infiniteRepetition = false;
    sdf.sdfType = 12;
    sdf.shapeScale = glm::vec3(5.5f, 4.25f, 3.0f);
    sdf.rotation = glm::vec3(15.0f, -30.0f, 45.0f);
    sdf.rotationSpeed = 0.75f;
    sdf.capsuleA = glm::vec3(-2.0f, 0.5f, 1.0f);
    sdf.capsuleB = glm::vec3(2.0f, -0.5f, -1.0f);
    sdf.capsuleRadius = 0.8f;
    sdf.torusRadii = glm::vec2(0.7f, 0.35f);
    sdf.taperedCylinderRadii = glm::vec2(0.2f, 0.6f);
    sdf.taperedCapsuleRadii = glm::vec2(0.6f, 0.2f);
    sdf.prismSides = 8;
    sdf.prismRadius = 1.5f;
    sdf.prismHalfDepth = 0.9f;
    sdf.spacing = 48.0f;
    sdf.jitter = 0.18f;
    sdf.seed = 37;
    sdf.positionMode = 2;
    sdf.fbmFrequency = 0.65f;
    sdf.fbmOctaves = 6;
    sdf.maskMode = AtmosphericSdfMaskMode::RidgedPerlin;
    sdf.maskFrequency = 0.14f;
    sdf.maskOctaves = 5;
    sdf.maskThreshold = 0.62f;
    sdf.maskMinScale = 0.25f;
    sdf.windDrivenPositions = true;
    sdf.organicRotation = true;
    sdf.surfaceMode = AtmosphericSdfSurfaceMode::Water;
    sdf.brushIndex = 17;
    sdf.fadeStart = 90.0f;
    sdf.fadeEnd = 540.0f;
    sdf.maxDistance = 620.0f;
    sdf.steps = 96;
    sdf.opacity = 0.7f;
    sdf.emission = 0.4f;
    sdf.roughness = 0.3f;
    sdf.color = glm::vec3(0.6f, 0.75f, 0.9f);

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
    source.weather.seasonState(weather::Season::Winter).aurora.intensity = 0.55f;
    source.weather.seasonState(weather::Season::Winter).aurora.iterations = 40;
    source.weather.seasonState(weather::Season::Winter).aurora.type =
        AuroraType::RidgedNoise;
    source.weather.dustSettings().enabled = true;
    source.weather.dustSettings().density = 0.77f;
    source.weather.dustSettings().coverage = 0.33f;
    source.weather.dustSettings().height = 62.0f;
    source.weather.dustSettings().baseHeight = 12.5f;
    source.weather.dustSettings().noiseScale = 0.025f;
    source.weather.dustSettings().octaves = 5;
    source.weather.dustSettings().turbulence = 0.72f;
    source.weather.dustSettings().domainWarp = 1.25f;
    source.weather.dustSettings().windResponse = 1.75f;
    source.weather.dustSettings().speed = 0.4f;
    source.weather.dustSettings().steps = 28;
    source.weather.dustSettings().maxDistance = 420.0f;
    source.weather.dustSettings().brightness = 1.3f;
    source.weather.dustSettings().color = glm::vec3(0.5f, 0.45f, 0.4f);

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
    check(restored.sky.aurora.enabled,
          "scene environment sky aurora flag round-trips");
    check(restored.sky.aurora.type == AuroraType::PlasmaVortex,
          "scene environment sky aurora type round-trips");
    check(near(restored.sky.aurora.intensity, source.sky.aurora.intensity),
          "scene environment sky aurora intensity round-trips");
    check(near(restored.sky.aurora.speed, source.sky.aurora.speed),
          "scene environment sky aurora speed round-trips");
    check(near(restored.sky.aurora.coverage, source.sky.aurora.coverage),
          "scene environment sky aurora coverage round-trips");
    check(near(restored.sky.aurora.height, source.sky.aurora.height),
          "scene environment sky aurora height round-trips");
    check(near(restored.sky.aurora.twist, source.sky.aurora.twist),
          "scene environment sky aurora twist round-trips");
    check(restored.sky.aurora.iterations == source.sky.aurora.iterations,
          "scene environment sky aurora iterations round-trip");
    check(near(restored.sky.aurora.glow, source.sky.aurora.glow),
          "scene environment sky aurora glow round-trips");
    check(near(restored.sky.aurora.colorLow, source.sky.aurora.colorLow),
          "scene environment sky aurora low colour round-trips");
    check(near(restored.sky.aurora.colorHigh, source.sky.aurora.colorHigh),
          "scene environment sky aurora high colour round-trips");
    check(restored.sky.moon.illusionEnabled &&
              near(restored.sky.moon.illusionMaxMagnification, 1.47f) &&
              near(restored.sky.moon.illusionHorizonInfluence, 0.72f) &&
              near(restored.sky.moon.illusionCurve, 3.1f),
          "scene environment Moon Illusion settings round-trip");
    check(!restored.sky.moon.atmosphericRefraction &&
              near(restored.sky.moon.atmosphericCompression, 0.43f) &&
              !restored.sky.moon.haloEnabled &&
              near(restored.sky.moon.haloIntensity, 0.67f) &&
              near(restored.sky.moon.haloRadiusDeg, 6.5f),
          "scene environment Moon atmospheric/halo settings round-trip");
    check(restored.sky.moon.moonlightEnabled &&
              near(restored.sky.moon.moonlightIntensity, 1.83f) &&
              near(restored.sky.moon.moonlightColor,
                   glm::vec3(0.7f, 0.8f, 0.95f)) &&
              !restored.sky.moon.moonlightPhaseIntensity &&
              !restored.sky.moon.moonlightAtmosphericAttenuation &&
              !restored.sky.moon.moonlightShadows &&
              near(restored.sky.moon.moonlightShadowSoftness, 27.5f),
          "scene environment Moonlight settings round-trip");
    const AtmosphericSdfSettings& restoredSdf =
        restored.atmosphere.atmosphericSdf;
    check(restoredSdf.enabled, "scene environment atmospheric SDF enable round-trips");
    check(!restoredSdf.infiniteRepetition,
          "scene environment atmospheric SDF repetition mode round-trips");
    check(restoredSdf.sdfType == source.atmosphere.atmosphericSdf.sdfType,
          "scene environment atmospheric SDF type round-trips");
    check(near(restoredSdf.shapeScale,
               source.atmosphere.atmosphericSdf.shapeScale),
          "scene environment atmospheric SDF shape scale round-trips");
    check(near(restoredSdf.rotation,
               source.atmosphere.atmosphericSdf.rotation),
          "scene environment atmospheric SDF rotation round-trips");
    check(near(restoredSdf.rotationSpeed,
               source.atmosphere.atmosphericSdf.rotationSpeed),
          "scene environment atmospheric SDF rotation speed round-trips");
    check(near(restoredSdf.capsuleA, source.atmosphere.atmosphericSdf.capsuleA),
          "scene environment atmospheric SDF capsule A round-trips");
    check(near(restoredSdf.capsuleB, source.atmosphere.atmosphericSdf.capsuleB),
          "scene environment atmospheric SDF capsule B round-trips");
    check(near(restoredSdf.capsuleRadius,
               source.atmosphere.atmosphericSdf.capsuleRadius),
          "scene environment atmospheric SDF capsule radius round-trips");
    check(near(restoredSdf.torusRadii.x,
               source.atmosphere.atmosphericSdf.torusRadii.x) &&
              near(restoredSdf.torusRadii.y,
                   source.atmosphere.atmosphericSdf.torusRadii.y),
          "scene environment atmospheric SDF torus radii round-trip");
    check(near(restoredSdf.taperedCylinderRadii.x,
               source.atmosphere.atmosphericSdf.taperedCylinderRadii.x) &&
              near(restoredSdf.taperedCylinderRadii.y,
                   source.atmosphere.atmosphericSdf.taperedCylinderRadii.y),
          "scene environment atmospheric SDF tapered cylinder radii round-trip");
    check(near(restoredSdf.taperedCapsuleRadii.x,
               source.atmosphere.atmosphericSdf.taperedCapsuleRadii.x) &&
              near(restoredSdf.taperedCapsuleRadii.y,
                   source.atmosphere.atmosphericSdf.taperedCapsuleRadii.y),
          "scene environment atmospheric SDF tapered capsule radii round-trip");
    check(restoredSdf.prismSides == source.atmosphere.atmosphericSdf.prismSides &&
              near(restoredSdf.prismRadius,
                   source.atmosphere.atmosphericSdf.prismRadius) &&
              near(restoredSdf.prismHalfDepth,
                   source.atmosphere.atmosphericSdf.prismHalfDepth),
          "scene environment atmospheric SDF prism parameters round-trip");
    check(near(restoredSdf.spacing,
               source.atmosphere.atmosphericSdf.spacing) &&
              near(restoredSdf.jitter, source.atmosphere.atmosphericSdf.jitter) &&
              restoredSdf.seed == source.atmosphere.atmosphericSdf.seed,
          "scene environment atmospheric SDF distribution round-trips");
    check(restoredSdf.positionMode ==
              source.atmosphere.atmosphericSdf.positionMode &&
              near(restoredSdf.fbmFrequency,
                   source.atmosphere.atmosphericSdf.fbmFrequency) &&
              restoredSdf.fbmOctaves ==
                  source.atmosphere.atmosphericSdf.fbmOctaves,
          "scene environment atmospheric SDF positioning mode round-trips");
    check(restoredSdf.windDrivenPositions && restoredSdf.organicRotation,
          "scene environment atmospheric SDF motion toggles round-trip");
    check(restoredSdf.surfaceMode ==
              AtmosphericSdfSurfaceMode::Water &&
              restoredSdf.brushIndex == 17,
          "scene environment atmospheric SDF surface mode and brush index round-trip");
    check(restoredSdf.maskMode == AtmosphericSdfMaskMode::RidgedPerlin &&
              near(restoredSdf.maskFrequency, 0.14f) &&
              restoredSdf.maskOctaves == 5 &&
              near(restoredSdf.maskThreshold, 0.62f) &&
              near(restoredSdf.maskMinScale, 0.25f),
          "scene environment atmospheric SDF mask settings round-trip");
    check(near(restoredSdf.fadeStart,
               source.atmosphere.atmosphericSdf.fadeStart) &&
              near(restoredSdf.fadeEnd,
                   source.atmosphere.atmosphericSdf.fadeEnd) &&
              near(restoredSdf.maxDistance,
                   source.atmosphere.atmosphericSdf.maxDistance) &&
              restoredSdf.steps == source.atmosphere.atmosphericSdf.steps,
          "scene environment atmospheric SDF distance and steps round-trip");
    check(near(restoredSdf.opacity,
               source.atmosphere.atmosphericSdf.opacity) &&
              near(restoredSdf.emission,
                   source.atmosphere.atmosphericSdf.emission) &&
              near(restoredSdf.roughness,
                   source.atmosphere.atmosphericSdf.roughness),
          "scene environment atmospheric SDF appearance round-trips");
    check(near(restoredSdf.color, source.atmosphere.atmosphericSdf.color),
          "scene environment atmospheric SDF colour round-trips");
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
    check(restored.weather.seasonState(weather::Season::Winter).aurora.enabled,
          "scene weather winter aurora enable round-trips");
    check(near(restored.weather.seasonState(weather::Season::Winter)
                   .aurora.intensity,
               0.55f),
          "scene weather winter aurora intensity round-trips");
    check(restored.weather.seasonState(weather::Season::Winter)
                  .aurora.iterations == 40,
          "scene weather winter aurora iterations round-trip");
    check(restored.weather.seasonState(weather::Season::Winter).aurora.type ==
              AuroraType::RidgedNoise,
          "scene weather winter aurora type round-trip");
    check(restored.weather.dustSettings().enabled &&
              near(restored.weather.dustSettings().density, 0.77f) &&
              near(restored.weather.dustSettings().coverage, 0.33f) &&
              restored.weather.dustSettings().octaves == 5,
          "scene weather dust block round-trips");
    check(restored.weather.dustSettings().steps == 28 &&
              near(restored.weather.dustSettings().maxDistance, 420.0f) &&
              near(restored.weather.dustSettings().color,
                   glm::vec3(0.5f, 0.45f, 0.4f)),
          "scene weather dust raymarch/appearance round-trips");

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
    testAuroraSettings();
    testAuroraWeatherSystem();
    testDustSettings();
    testDustWeatherSystem();
    testTreeLightEmitter();
    testExtraPointLightUpload();
    testAtmosphericSdfSettings();
    testMoonModelAndMoonlight();
    testSceneEnvironments();
    testEnvironmentSerialization();

    std::cout << checks << " checks, " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}
