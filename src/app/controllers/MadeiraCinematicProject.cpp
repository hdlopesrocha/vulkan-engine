#include "src/app/controllers/MadeiraCinematicProject.hpp"

#include <array>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/animation/AnimationJson.hpp"
#include "src/core/animation/AnimationSequence.hpp"
#include "src/core/animation/AnimationTrack.hpp"
#include "src/core/animation/OverlayLayer.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneDocumentLayer.hpp"

namespace {

// 8 s / 30 FPS shot keys. Times (s), positions and look targets are metres in
// Madeira scene space (UTM 28N origin 333000 E / 3626500 N, +X east, +Z south).
// The path was laid out from the Copernicus GLO-30 DSM and the real OSM
// Ribeira da Janela centreline:
//   0.0 s  high aerial over the Atlantic south of Madeira framing the island
//   2.4 s  gliding north-west across the interior towards the river valley
//   4.8 s  descending over the upper/middle valley
//   6.0 s  entering the forested lower valley above the river
//   8.0 s  low valley/river view looking north along the forested corridor
constexpr std::array<MadeiraCinematicProject::CameraKey, 8> kPositionKeys{{
    {0.0, glm::vec3(-25000.0f, 7600.0f, 31500.0f)},
    {1.2, glm::vec3(-30500.0f, 5000.0f, 17500.0f)},
    {2.4, glm::vec3(-33800.0f, 2600.0f, 4500.0f)},
    {3.6, glm::vec3(-35800.0f, 1250.0f, -4200.0f)},
    {4.8, glm::vec3(-36450.0f, 720.0f, -6900.0f)},
    {6.0, glm::vec3(-36520.0f, 470.0f, -7900.0f)},
    {7.0, glm::vec3(-36400.0f, 350.0f, -8300.0f)},
    {8.0, glm::vec3(-36280.0f, 290.0f, -8620.0f)},
}};

constexpr std::array<MadeiraCinematicProject::CameraKey, 8> kTargetKeys{{
    {0.0, glm::vec3(-31000.0f, 500.0f, -2500.0f)},
    {1.2, glm::vec3(-33500.0f, 450.0f, -4500.0f)},
    {2.4, glm::vec3(-35500.0f, 380.0f, -6500.0f)},
    {3.6, glm::vec3(-36500.0f, 320.0f, -7700.0f)},
    {4.8, glm::vec3(-36450.0f, 280.0f, -8450.0f)},
    {6.0, glm::vec3(-36250.0f, 250.0f, -8800.0f)},
    {7.0, glm::vec3(-36050.0f, 220.0f, -9200.0f)},
    {8.0, glm::vec3(-35800.0f, 210.0f, -9500.0f)},
}};

constexpr std::array<MadeiraCinematicProject::CameraKey, 8> kFovKeys{{
    {0.0, glm::vec3(52.0f, 0.0f, 0.0f)},
    {1.2, glm::vec3(50.0f, 0.0f, 0.0f)},
    {2.4, glm::vec3(46.0f, 0.0f, 0.0f)},
    {3.6, glm::vec3(44.0f, 0.0f, 0.0f)},
    {4.8, glm::vec3(48.0f, 0.0f, 0.0f)},
    {6.0, glm::vec3(54.0f, 0.0f, 0.0f)},
    {7.0, glm::vec3(58.0f, 0.0f, 0.0f)},
    {8.0, glm::vec3(60.0f, 0.0f, 0.0f)},
}};

constexpr std::array<MadeiraCinematicProject::CameraKey, 5> kRollKeys{{
    {0.0, glm::vec3(0.0f, 0.0f, 0.0f)},
    {2.4, glm::vec3(-1.2f, 0.0f, 0.0f)},
    {4.8, glm::vec3(0.5f, 0.0f, 0.0f)},
    {6.4, glm::vec3(-0.35f, 0.0f, 0.0f)},
    {8.0, glm::vec3(0.0f, 0.0f, 0.0f)},
}};

geojson::Value jsonNumber(double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    return v;
}

geojson::Value jsonString(const std::string& value) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = value;
    return v;
}

geojson::Value jsonBool(bool value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Bool;
    v.boolean = value;
    return v;
}

void addConstantFloat(AnimationSequence& seq, const char* id, const char* name,
                      float value) {
    AnimationTrack& track = seq.ensureTrack(id, InterpolationMode::Constant);
    track.displayName = name;
    track.addKeyframe(0.0, AnimationValue::fromFloat(value),
                      InterpolationMode::Constant);
    track.addKeyframe(MadeiraCinematicProject::kDurationSeconds,
                      AnimationValue::fromFloat(value),
                      InterpolationMode::Constant);
}

void addConstantColor(AnimationSequence& seq, const char* id, const char* name,
                      const glm::vec3& color) {
    AnimationTrack& track = seq.ensureTrack(id, InterpolationMode::Constant);
    track.displayName = name;
    track.addKeyframe(0.0, AnimationValue::fromColor(color),
                      InterpolationMode::Constant);
    track.addKeyframe(MadeiraCinematicProject::kDurationSeconds,
                      AnimationValue::fromColor(color),
                      InterpolationMode::Constant);
}

void addLinearFloat(AnimationSequence& seq, const char* id, const char* name,
                    std::initializer_list<std::pair<double, float>> keys) {
    AnimationTrack& track = seq.ensureTrack(id, InterpolationMode::Linear);
    track.displayName = name;
    for (const auto& [time, value] : keys) {
        track.addKeyframe(time, AnimationValue::fromFloat(value),
                          InterpolationMode::Linear);
    }
}

} // namespace

std::span<const MadeiraCinematicProject::CameraKey>
MadeiraCinematicProject::positionKeys() {
    return kPositionKeys;
}

std::span<const MadeiraCinematicProject::CameraKey>
MadeiraCinematicProject::targetKeys() {
    return kTargetKeys;
}

std::span<const MadeiraCinematicProject::CameraKey>
MadeiraCinematicProject::fovKeys() {
    return kFovKeys;
}

std::span<const MadeiraCinematicProject::CameraKey>
MadeiraCinematicProject::rollKeys() {
    return kRollKeys;
}

bool MadeiraCinematicProject::isAutotestMode(const std::string& mode) {
    return mode == "madeira_river" || mode == "madeira-river" ||
           mode == "madeira_cinematic" || mode == "madeira-cinematic";
}

bool MadeiraCinematicProject::sceneForestSettled(
    bool anyForestLayer, bool allAttached, uint64_t sceneForestRevision) {
    if (!anyForestLayer) return true;
    if (sceneForestRevision > 0) return true;
    return allAttached;
}

RenderSettings MadeiraCinematicProject::defaultRenderSettings(
    const std::string& outputDirectory) {
    RenderSettings rs;
    rs.width = static_cast<uint32_t>(kDefaultWidth);
    rs.height = static_cast<uint32_t>(kDefaultHeight);
    rs.outputDirectory = outputDirectory;
    rs.manifestPath = "manifest.json";
    rs.videoPath = kVideoFileName;
    rs.outputMode = OutputMode::Mp4;
    rs.streamingEncode = false;
    rs.keepImageSequence = false;
    rs.imageFormat = ImageFormat::Png;
    rs.videoCodec = VideoCodec::H264;
    rs.crf = 18;
    rs.audioEnabled = false;
    rs.frameRangeAll = true;
    rs.frameStart = -1;
    rs.frameEnd = -1;
    rs.resume = false;
    rs.overwriteExisting = true;
    rs.motionBlur = false;
    rs.temporalSamples = 1;
    rs.qualityPreset = RenderQualityPreset::Custom;
    rs.overrideRaycastPixelSize = -1;
    rs.overrideSdfMaxSteps = -1;
    rs.overrideSdfSmokeSamples = -1;
    rs.overrideShadowMaxSteps = -1;
    rs.overrideVegetationRenderScalePercent = -1;
    rs.overrideCloudRaymarchSteps = -1;
    rs.overrideCloudLightSteps = -1;
    rs.overrideReflections = -1;
    rs.overrideRefractions = -1;
    rs.overrideShadows = -1;
    rs.overrideClouds = -1;
    rs.overrideVegetation = -1;
    rs.overrideRayMarching = -1;
    return rs;
}

AnimationProject MadeiraCinematicProject::buildProject(
    const std::string& scenePath, const SceneDocument* document,
    const RenderSettings& settings) {
    AnimationProject project;
    project.name = kProjectName;
    project.description =
        "Deterministic 8 s tropical/subtropical Madeira cinematic: high "
        "aerial establishing view over the Atlantic and island, smooth "
        "Catmull-Rom glide/zoom north-west into the Ribeira da Janela OSM "
        "river valley, descent through dense OSM-mapped laurisilva and the "
        "Madeira tropical foreground vegetation (laurel/mahogany/til canopy, "
        "banana plants and riparian trees along the river corridor), ending "
        "low in the forested valley looking along the river (240 frames at "
        "30 FPS, 1920x1080 H.264, Maximum-quality Custom render).";
    project.sceneRecipe.sceneType = kSceneTypeId;
    project.sceneRecipe.sceneName = kSceneTitle;
    project.sceneRecipe.worldSize = 262144.0f;
    project.sceneRecipe.chunkSize = 200.0f;
    project.sceneRecipe.seed = 20261223ull;
    project.sceneRecipe.requiredFeatures = {
        "scene-document-v1", "gdal-satellite-dem", "osm-forest", "osm-water",
        "scene-forest", "madeira-cinematic-vegetation", "cinematic-camera"};
    if (document) {
        project.sceneRecipe.worldSize = document->worldSize;
        project.sceneRecipe.chunkSize = document->chunkSize;
        project.sceneRecipe.seed = document->seed;
        project.sceneRecipe.sceneConfiguration = document->sceneConfiguration;
        project.sceneRecipe.terrainConfiguration = document->terrainConfiguration;
        project.sceneRecipe.initialEnvironment = document->initialEnvironment;
        project.sceneRecipe.proceduralSeeds = document->proceduralSeeds;
        project.sceneRecipe.materials = document->materials;
        project.sceneRecipe.dependencyVersions = document->dependencyVersions;
        project.sceneRecipe.requiredFeatures = document->requiredFeatures;
        project.sceneRecipe.objects = document->objects;
        project.sceneRecipe.assets = document->assets;
        project.sceneRecipe.dynamicLayers.clear();
        for (const SceneDocumentLayer& layer : document->dynamicLayers) {
            geojson::Value entry = layer.extraFields.isObject()
                                       ? layer.extraFields
                                       : geojson::Value{};
            if (!entry.isObject()) {
                entry = geojson::Value{};
                entry.type = geojson::Value::Type::Object;
            }
            if (layer.id >= 0) {
                animationJsonSetMember(
                    entry, "layerId", jsonString(std::to_string(layer.id)));
            }
            animationJsonSetMember(entry, "id",
                                   jsonNumber(static_cast<double>(layer.id)));
            animationJsonSetMember(entry, "name", jsonString(layer.name));
            animationJsonSetMember(entry, "renderer", jsonString(layer.renderer));
            if (!layer.role.empty())
                animationJsonSetMember(entry, "role", jsonString(layer.role));
            animationJsonSetMember(entry, "enabled", jsonBool(layer.enabled));
            project.sceneRecipe.dynamicLayers.push_back(std::move(entry));
        }
    }
    project.setSceneReference(scenePath, kSceneTitle, 0, kSceneTypeId);
    project.setFrameRate(static_cast<double>(kFrameRate));
    project.durationSeconds = kDurationSeconds;
    project.ensureDefaultSequence();
    AnimationSequence& seq = project.sequences[0];
    seq.name = kSequenceName;
    seq.durationSeconds = kDurationSeconds;
    seq.transition.type = SequenceTransition::Type::Cut;
    seq.overlayLayers = OverlayLayer::brandingDefaults();
    seq.renderSettings = settings;
    project.renderSettings = settings;

    seq.camera.lookAtTargetActive = true;
    seq.camera.showPath = true;

    AnimationTrack& pos =
        seq.ensureTrack("camera.position", InterpolationMode::CatmullRom);
    pos.displayName = "Camera Position";
    for (const CameraKey& key : kPositionKeys) {
        pos.addKeyframe(key.timeSeconds, AnimationValue::fromVec3(key.value),
                        InterpolationMode::CatmullRom);
    }
    AnimationTrack& target =
        seq.ensureTrack("camera.target", InterpolationMode::CatmullRom);
    target.displayName = "Camera Target";
    for (const CameraKey& key : kTargetKeys) {
        target.addKeyframe(key.timeSeconds, AnimationValue::fromVec3(key.value),
                           InterpolationMode::CatmullRom);
    }
    AnimationTrack& fov =
        seq.ensureTrack("camera.fov", InterpolationMode::Linear);
    fov.displayName = "Camera FOV";
    for (const CameraKey& key : kFovKeys) {
        fov.addKeyframe(key.timeSeconds,
                        AnimationValue::fromFloat(key.value.x),
                        InterpolationMode::Linear);
    }
    AnimationTrack& roll =
        seq.ensureTrack("camera.roll", InterpolationMode::Linear);
    roll.displayName = "Camera Roll";
    for (const CameraKey& key : kRollKeys) {
        roll.addKeyframe(key.timeSeconds,
                         AnimationValue::fromFloat(key.value.x),
                         InterpolationMode::Linear);
    }

    // Tropical/subtropical Atlantic afternoon environment tracks. They pin
    // the weather selection and the authored sky/cloud/atmosphere/wind/water
    // values deterministically for the offline shot while still providing
    // gentle editable drifts (sun, cloud coverage, trade-wind gusts, swell).
    addConstantFloat(seq, "environment.season", "Season (Summer)", 1.0f);
    addConstantFloat(seq, "environment.timeOfDay",
                     "Time Of Day (Afternoon)", 3.0f);
    addConstantFloat(seq, "environment.weatherPreset",
                     "Weather (Partly Cloudy)", 1.0f);
    addLinearFloat(seq, "environment.sunAzimuth", "Sun Azimuth",
                   {{0.0, 225.0f}, {4.0, 228.0f}, {8.0, 231.0f}});
    addLinearFloat(seq, "environment.sunElevation", "Sun Elevation",
                   {{0.0, 48.0f}, {4.0, 46.5f}, {8.0, 45.0f}});
    addConstantColor(seq, "environment.sky.horizonColor", "Sky Horizon Color",
                     glm::vec3(0.58f, 0.80f, 0.94f));
    addConstantColor(seq, "environment.sky.zenithColor", "Sky Zenith Color",
                     glm::vec3(0.05f, 0.20f, 0.50f));
    addLinearFloat(seq, "environment.sky.warmth", "Sky Warmth",
                   {{0.0, 0.12f}, {8.0, 0.16f}});
    addLinearFloat(seq, "environment.atmosphere.density", "Fog Density",
                   {{0.0, 0.000065f}, {4.0, 0.000075f}, {8.0, 0.000068f}});
    addLinearFloat(seq, "environment.atmosphere.distanceDensity",
                   "Distance Haze",
                   {{0.0, 0.000008f}, {8.0, 0.000010f}});
    addConstantColor(seq, "environment.atmosphere.color", "Fog Color",
                     glm::vec3(0.60f, 0.78f, 0.92f));
    addLinearFloat(seq, "environment.atmosphere.scattering",
                   "Atmosphere Scattering",
                   {{0.0, 1.08f}, {8.0, 1.14f}});
    addLinearFloat(seq, "environment.clouds.coverage", "Cloud Low Coverage",
                   {{0.0, 0.48f}, {4.0, 0.54f}, {8.0, 0.50f}});
    addLinearFloat(seq, "environment.clouds.midCoverage", "Cloud Mid Coverage",
                   {{0.0, 0.38f}, {4.0, 0.44f}, {8.0, 0.40f}});
    addLinearFloat(seq, "environment.clouds.highCoverage",
                   "Cloud High Coverage",
                   {{0.0, 0.26f}, {4.0, 0.32f}, {8.0, 0.28f}});
    addLinearFloat(seq, "environment.clouds.timeScale", "Cloud Time Scale",
                   {{0.0, 0.42f}, {8.0, 0.52f}});
    addLinearFloat(seq, "environment.clouds.windResponse",
                   "Cloud Wind Response", {{0.0, 2.8f}, {8.0, 3.2f}});
    addLinearFloat(seq, "environment.clouds.exposure", "Cloud Exposure",
                   {{0.0, 1.02f}, {8.0, 1.06f}});
    addLinearFloat(seq, "environment.wind.speed", "Wind Speed",
                   {{0.0, 0.85f}, {4.0, 1.00f}, {8.0, 0.92f}});
    addLinearFloat(seq, "environment.wind.amplitude", "Wind Amplitude",
                   {{0.0, 11.5f}, {4.0, 13.5f}, {8.0, 12.0f}});
    addConstantColor(seq, "environment.water.color",
                     "Ocean Water Color", glm::vec3(0.035f, 0.30f, 0.44f));
    addLinearFloat(seq, "environment.water.waveAmplitude", "Swell Amplitude",
                   {{0.0, 7.8f}, {4.0, 9.2f}, {8.0, 8.6f}});
    addLinearFloat(seq, "environment.water.waveSpeed", "Swell Speed",
                   {{0.0, 31.0f}, {8.0, 34.0f}});

    // Deterministic simulation weather block aligned with the authored
    // tropical afternoon so hostReset()/simulation never rewrites the shot;
    // snow stays disabled and the air temperature is warm.
    {
        geojson::Value simWeather;
        simWeather.type = geojson::Value::Type::Object;
        animationJsonSetMember(simWeather, "enabled", jsonBool(true));
        animationJsonSetMember(simWeather, "preset", jsonNumber(1.0));
        animationJsonSetMember(simWeather, "season", jsonNumber(1.0));
        animationJsonSetMember(simWeather, "timeOfDay", jsonNumber(3.0));
        animationJsonSetMember(simWeather, "snow", jsonNumber(0.0));
        animationJsonSetMember(simWeather, "temperatureC", jsonNumber(23.0));
        project.simulation.weather = simWeather;
        geojson::Value simSnow;
        simSnow.type = geojson::Value::Type::Object;
        animationJsonSetMember(simSnow, "enabled", jsonBool(false));
        animationJsonSetMember(simSnow, "amount", jsonNumber(0.0));
        project.simulation.snow = simSnow;
    }

    project.activeSequenceIndex = 0;
    return project;
}
