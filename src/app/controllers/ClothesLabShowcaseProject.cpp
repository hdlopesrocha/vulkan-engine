#include "src/app/controllers/ClothesLabShowcaseProject.hpp"

#include <array>
#include <cstring>
#include <utility>

#include "src/core/animation/AnimationSequence.hpp"
#include "src/core/animation/AnimationTrack.hpp"
#include "src/core/animation/OverlayLayer.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"

namespace {

// Canonical 4.0 s timeline:
//   0.0-0.5  casual intro (slightly elevated three-quarter)
//   0.5-1.4  winter layered silhouette (outfit replacement)
//   1.4-2.0  urban streetwear layered look
//   2.0-3.0  material/construction close-ups (outfit.urban live material edits)
//   3.0-3.5  animation movement (outfit.winter walking pose + deformation)
//   3.5-4.0  final wide layered winter outfit composition
constexpr std::array<ClothesLabShowcaseProject::CameraKey, 9>
    kPositionKeys4{{
        {0.00, glm::vec3(2.10f, 1.38f, 2.55f)},
        {0.45, glm::vec3(1.72f, 1.36f, 2.66f)},
        {0.95, glm::vec3(2.18f, 1.45f, 2.46f)},
        {1.45, glm::vec3(1.88f, 1.34f, 2.36f)},
        {2.00, glm::vec3(0.72f, 1.29f, 1.25f)},
        {2.50, glm::vec3(0.84f, 1.02f, 1.00f)},
        {3.00, glm::vec3(1.76f, 1.28f, 2.25f)},
        {3.50, glm::vec3(1.56f, 1.26f, 2.45f)},
        {4.00, glm::vec3(2.15f, 1.38f, 2.68f)},
    }};

constexpr std::array<ClothesLabShowcaseProject::CameraKey, 8>
    kTargetKeys4{{
        {0.00, glm::vec3(0.0f, 1.00f, 0.0f)},
        {0.50, glm::vec3(0.0f, 1.00f, 0.0f)},
        {1.40, glm::vec3(0.0f, 1.00f, 0.0f)},
        {2.00, glm::vec3(0.0f, 1.24f, 0.0f)},
        {2.50, glm::vec3(0.0f, 1.00f, 0.0f)},
        {3.00, glm::vec3(0.0f, 0.98f, 0.0f)},
        {3.50, glm::vec3(0.0f, 0.98f, 0.0f)},
        {4.00, glm::vec3(0.0f, 1.00f, 0.0f)},
    }};

constexpr std::array<ClothesLabShowcaseProject::CameraKey, 5> kFovKeys4{{
    {0.00, glm::vec3(42.0f, 0.0f, 0.0f)},
    {1.95, glm::vec3(42.0f, 0.0f, 0.0f)},
    {2.00, glm::vec3(36.0f, 0.0f, 0.0f)},
    {2.50, glm::vec3(36.0f, 0.0f, 0.0f)},
    {2.75, glm::vec3(42.0f, 0.0f, 0.0f)},
}};
constexpr std::array<ClothesLabShowcaseProject::CameraKey, 1> kRollKeys{{
    {0.00, glm::vec3(0.0f, 0.0f, 0.0f)},
}};

constexpr std::array<ClothesLabShowcaseProject::CameraKey, 11>
    kPositionKeys8{{
        {0.00, glm::vec3(2.10f, 1.38f, 2.55f)},
        {0.90, glm::vec3(2.18f, 1.42f, 2.50f)},
        {1.60, glm::vec3(1.74f, 1.34f, 2.62f)},
        {2.30, glm::vec3(2.08f, 1.42f, 2.50f)},
        {3.20, glm::vec3(0.72f, 1.29f, 1.25f)},
        {3.80, glm::vec3(0.84f, 1.02f, 1.00f)},
        {4.40, glm::vec3(2.04f, 1.32f, 2.42f)},
        {5.30, glm::vec3(0.86f, 1.04f, 1.05f)},
        {6.40, glm::vec3(1.78f, 1.28f, 2.28f)},
        {7.20, glm::vec3(1.56f, 1.26f, 2.45f)},
        {8.00, glm::vec3(2.15f, 1.38f, 2.68f)},
    }};
constexpr std::array<ClothesLabShowcaseProject::CameraKey, 10>
    kTargetKeys8{{
        {0.00, glm::vec3(0.0f, 1.00f, 0.0f)},
        {0.90, glm::vec3(0.0f, 1.00f, 0.0f)},
        {1.60, glm::vec3(0.0f, 1.00f, 0.0f)},
        {2.30, glm::vec3(0.0f, 1.00f, 0.0f)},
        {3.20, glm::vec3(0.0f, 1.24f, 0.0f)},
        {3.80, glm::vec3(0.0f, 1.00f, 0.0f)},
        {4.40, glm::vec3(0.0f, 1.00f, 0.0f)},
        {5.30, glm::vec3(0.0f, 1.02f, 0.0f)},
        {6.40, glm::vec3(0.0f, 0.98f, 0.0f)},
        {8.00, glm::vec3(0.0f, 1.00f, 0.0f)},
    }};
constexpr std::array<ClothesLabShowcaseProject::CameraKey, 9> kFovKeys8{{
    {0.00, glm::vec3(42.0f, 0.0f, 0.0f)},
    {3.15, glm::vec3(42.0f, 0.0f, 0.0f)},
    {3.20, glm::vec3(36.0f, 0.0f, 0.0f)},
    {3.80, glm::vec3(36.0f, 0.0f, 0.0f)},
    {3.95, glm::vec3(42.0f, 0.0f, 0.0f)},
    {5.25, glm::vec3(42.0f, 0.0f, 0.0f)},
    {5.30, glm::vec3(36.0f, 0.0f, 0.0f)},
    {6.35, glm::vec3(36.0f, 0.0f, 0.0f)},
    {6.40, glm::vec3(42.0f, 0.0f, 0.0f)},
}};

void addFovTrack(AnimationSequence& seq, std::span<const ClothesLabShowcaseProject::CameraKey> keys) {
    AnimationTrack& fov = seq.ensureTrack("camera.fov", InterpolationMode::Linear);
    fov.displayName = "Camera FOV";
    for (const auto& key : keys)
        fov.addKeyframe(key.timeSeconds, AnimationValue::fromFloat(key.value.x),
                        InterpolationMode::Linear);
}

}  // namespace

std::span<const ClothesLabShowcaseProject::CameraKey>
ClothesLabShowcaseProject::positionKeys(bool extended) {
    if (extended)
        return std::span<const CameraKey>(kPositionKeys8.data(),
                                          kPositionKeys8.size());
    return std::span<const CameraKey>(kPositionKeys4.data(),
                                      kPositionKeys4.size());
}

std::span<const ClothesLabShowcaseProject::CameraKey>
ClothesLabShowcaseProject::targetKeys(bool extended) {
    if (extended)
        return std::span<const CameraKey>(kTargetKeys8.data(),
                                          kTargetKeys8.size());
    return std::span<const CameraKey>(kTargetKeys4.data(),
                                      kTargetKeys4.size());
}

std::span<const ClothesLabShowcaseProject::CameraKey>
ClothesLabShowcaseProject::fovKeys(bool extended) {
    if (extended)
        return std::span<const CameraKey>(kFovKeys8.data(), kFovKeys8.size());
    return std::span<const CameraKey>(kFovKeys4.data(), kFovKeys4.size());
}

bool ClothesLabShowcaseProject::isAutotestMode(const std::string& mode) {
    return mode == "clothes_lab_showcase" ||
           mode == "clothes-lab-showcase" ||
           mode == "clothes_lab" ||
           mode == "clothes-showcase" ||
           mode == "clothes_lab_showcase_extended" ||
           mode == "clothes-lab-showcase-extended";
}

bool ClothesLabShowcaseProject::isExtendedMode(const std::string& mode) {
    return mode == "clothes_lab_showcase_extended" ||
           mode == "clothes-lab-showcase-extended";
}

RenderSettings ClothesLabShowcaseProject::defaultRenderSettings(
    const std::string& outputDirectory, bool extended) {
    RenderSettings rs;
    rs.width = static_cast<uint32_t>(kDefaultWidth);
    rs.height = static_cast<uint32_t>(kDefaultHeight);
    rs.outputDirectory = outputDirectory;
    rs.manifestPath = "manifest.json";
    rs.videoPath = extended ? kExtendedVideoFileName : kVideoFileName;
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

AnimationProject ClothesLabShowcaseProject::buildProject(
    const std::string& scenePath, const SceneDocument* document,
    const RenderSettings& settings, bool extended) {
    AnimationProject project;
    project.name = extended ? kExtendedProjectName : kProjectName;
    project.description = extended
        ? "Extended 8 s Clothes Lab showcase edit showing all five real outfits "
          "(Casual, Sportswear, Formal, Urban Streetwear, Winter Layer), live "
          "material/construction close-ups, layered animation and final wide "
          "winter outfit. Optional secondary edit; canonical deliverable is 4 s."
        : "Canonical four-second Clothes Lab cinematic: casual intro, winter "
          "layered replacement, urban streetwear, live fabric/construction "
          "close-up edits, animated deformation and final wide layered winter "
          "outfit. Uses the real catalogue/outfit/material runtime and human "
          "character, not pre-recorded footage.";
    project.sceneRecipe.sceneType = kSceneTypeId;
    project.sceneRecipe.sceneName = kSceneTitle;
    project.sceneRecipe.worldSize = 16.0f;
    project.sceneRecipe.chunkSize = 2.0f;
    project.sceneRecipe.seed = 20261229ull;
    project.sceneRecipe.requiredFeatures = {
        "scene-document-v1", "dynamic-sdf", "character", "human-character"};
    if (document) {
        project.sceneRecipe.worldSize = document->worldSize;
        project.sceneRecipe.chunkSize = document->chunkSize;
        project.sceneRecipe.seed = document->seed;
        project.sceneRecipe.sceneConfiguration = document->sceneConfiguration;
        project.sceneRecipe.terrainConfiguration =
            document->terrainConfiguration;
        project.sceneRecipe.initialEnvironment = document->initialEnvironment;
        project.sceneRecipe.proceduralSeeds = document->proceduralSeeds;
        project.sceneRecipe.materials = document->materials;
        project.sceneRecipe.dependencyVersions = document->dependencyVersions;
        project.sceneRecipe.requiredFeatures = document->requiredFeatures;
        project.sceneRecipe.objects = document->objects;
        project.sceneRecipe.assets = document->assets;
        project.sceneRecipe.dynamicLayers.clear();
    }
    project.setSceneReference(scenePath, kSceneTitle, 0, kSceneTypeId);
    project.setFrameRate(static_cast<double>(kFrameRate));
    project.durationSeconds = extended ? kExtendedDurationSeconds
                                       : kDurationSeconds;
    project.ensureDefaultSequence();
    AnimationSequence& seq = project.sequences[0];
    seq.name = extended ? kExtendedSequenceName : kSequenceName;
    seq.durationSeconds = project.durationSeconds;
    seq.transition.type = SequenceTransition::Type::Cut;
    seq.overlayLayers = OverlayLayer::brandingDefaults();
    seq.renderSettings = settings;
    project.renderSettings = settings;
    seq.camera.lookAtTargetActive = true;
    seq.camera.showPath = true;
    seq.camera.defaultFovDegrees = 42.0f;

    AnimationTrack& pos =
        seq.ensureTrack("camera.position", InterpolationMode::CatmullRom);
    pos.displayName = "Camera Position";
    for (const CameraKey& key : positionKeys(extended))
        pos.addKeyframe(key.timeSeconds, AnimationValue::fromVec3(key.value),
                        InterpolationMode::CatmullRom);
    AnimationTrack& target =
        seq.ensureTrack("camera.target", InterpolationMode::Linear);
    target.displayName = "Camera Target";
    for (const CameraKey& key : targetKeys(extended))
        target.addKeyframe(key.timeSeconds, AnimationValue::fromVec3(key.value),
                           InterpolationMode::Linear);
    addFovTrack(seq, fovKeys(extended));
    AnimationTrack& roll =
        seq.ensureTrack("camera.roll", InterpolationMode::Linear);
    roll.displayName = "Camera Roll";
    for (const CameraKey& key : kRollKeys)
        roll.addKeyframe(extended ? 0.0 : key.timeSeconds,
                         AnimationValue::fromFloat(key.value.x),
                         InterpolationMode::Linear);
    if (extended)
        roll.addKeyframe(kExtendedDurationSeconds,
                         AnimationValue::fromFloat(0.0f),
                         InterpolationMode::Linear);
    return project;
}
