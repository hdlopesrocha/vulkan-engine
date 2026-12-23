// CPU contract test for the dedicated human anatomy validation scene, its
// validation-view metadata, setup/pose-preset reachability and the clean
// one-frame-per-view inspection Animation Studio project. No Vulkan device,
// window or app is used.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/animation/AnimationClock.hpp"
#include "src/core/animation/AnimationProject.hpp"
#include "src/core/animation/AnimationSequence.hpp"
#include "src/core/animation/AnimationTrack.hpp"
#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterAnatomyValidation.hpp"
#include "src/core/character/CharacterDefinition.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/FacialParameters.hpp"
#include "src/core/character/HandParameters.hpp"
#include "src/core/character/PosePreset.hpp"
#include "src/core/character/PosePresetCatalogue.hpp"
#include "src/core/character/SkeletonPose.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/world/characters/HumanAnatomyValidationProject.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneDocumentLibrary.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 100) std::cout << "FAIL: " << what << "\n";
    }
}

bool nearf(float a, float b, float eps = 1.0e-4f) {
    return std::isfinite(a) && std::isfinite(b) && std::abs(a - b) <= eps;
}

bool nearVec3(const glm::vec3& a, const glm::vec3& b, float eps = 1.0e-4f) {
    return nearf(a.x, b.x, eps) && nearf(a.y, b.y, eps) &&
           nearf(a.z, b.z, eps);
}

bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool finiteQuat(const glm::quat& q) {
    return std::isfinite(q.x) && std::isfinite(q.y) &&
           std::isfinite(q.z) && std::isfinite(q.w);
}

void testValidationScenes() {
    SceneDocumentLibrary library;
    std::string error;
    check(library.loadBuiltins(&error),
          "built-in scene document library loads: " + error);

    const SceneDocument* validation =
        library.findByType(HumanAnatomyValidationProject::kSceneTypeId);
    check(validation != nullptr,
          "human-anatomy-validation scene document present");
    if (!validation) return;
    check(validation->validate(&error),
          "human-anatomy-validation scene validates: " + error);
    check(validation->sceneType == HumanAnatomyValidationProject::kSceneTypeId &&
              validation->sceneName ==
                  HumanAnatomyValidationProject::kSceneTitle &&
              validation->displayName ==
                  HumanAnatomyValidationProject::kSceneTitle &&
              validation->category == "Characters" && validation->editable &&
              !validation->testShapePicker && !validation->musicReactive &&
              !validation->globalForest && !validation->sceneForest,
          "validation scene identity/presentation flags");
    check(validation->worldSize == 16.0f && validation->chunkSize == 2.0f &&
              validation->seed == 20261223ull,
          "validation scene deterministic world bounds/seed");
    check(validation->requiredFeatures.size() >= 4,
          "validation scene lists required features");
    bool hasAnatomyFeature = false;
    for (const std::string& feature : validation->requiredFeatures)
        if (feature == "character-anatomy") hasAnatomyFeature = true;
    check(hasAnatomyFeature, "validation scene requires character-anatomy");

    const CharacterValidationCamera* threeQuarter =
        CharacterAnatomyValidation::findCamera("three-quarter");
    check(threeQuarter != nullptr, "core three-quarter validation camera present");
    if (threeQuarter) {
        check(validation->camera.valid &&
                  nearVec3(validation->camera.position, threeQuarter->position) &&
                  nearf(validation->camera.farPlane, 200.0f),
              "validation scene default camera matches three-quarter view");
    }
    check(validation->lights.size() >= 4,
          "validation scene authors neutral studio light rig");
    bool hasShadowKey = false;
    bool hasPointFill = false;
    for (const SceneDocumentLight& light : validation->lights) {
        if (light.type == SceneDocumentLight::Type::Directional &&
            light.castShadows && light.enabled)
            hasShadowKey = true;
        if (light.type == SceneDocumentLight::Type::Point && light.enabled)
            hasPointFill = true;
        check(light.validate(&error),
              "validation scene light validates: " + light.name);
    }
    check(hasShadowKey && hasPointFill,
          "validation scene has shadow key and point fill/rim lights");
    check(validation->initialEnvironment.isObject() &&
              documentJsonMember(validation->initialEnvironment, "weather") &&
              documentJsonMember(validation->initialEnvironment, "sky") &&
              documentJsonMember(validation->initialEnvironment, "sun") &&
              documentJsonMember(validation->initialEnvironment, "atmosphere"),
          "validation scene authors neutral daylight environment");
    check(validation->objects.size() == 1 &&
              validation->objects.front().isObject(),
          "validation scene authors the neutral ground slab object");

    const geojson::Value* characterNode =
        validation->configObject("character");
    check(characterNode && characterNode->isObject(),
          "validation scene has character configuration");
    if (characterNode) {
        const geojson::Value* anatomy =
            documentJsonMember(*characterNode, "anatomy");
        check(anatomy && anatomy->isObject(),
              "validation scene character authors explicit anatomy block");
        CharacterDefinition definition;
        check(definition.fromJson(*characterNode, &error),
              "validation scene character definition parses: " + error);
        check(definition.validate(&error),
              "validation scene character definition validates: " + error);
        check(definition.anatomy.schemaVersion == 1 &&
                  definition.anatomy.bodyType == BodyTypePreset::Average &&
                  definition.anatomy.validate(&error),
              "parsed anatomy profile is valid average adult subject");
        check(definition.anatomy.microMotionEnabled &&
                  nearf(definition.anatomy.breathingRateHz, 0.25f) &&
                  nearf(definition.anatomy.heartbeatAmplitude, 0.15f) &&
                  definition.anatomy.visualizationMode ==
                      CharacterVisualizationMode::Complete,
              "authored anatomy profile carries neutral inspection defaults");
    }

    check(HumanAnatomyValidationProject::validateDocumentViews(validation,
                                                               &error),
          "validation scene view metadata matches the anatomy catalogue: " +
              error);
    const std::vector<CharacterValidationCamera> views =
        HumanAnatomyValidationProject::viewsFromDocument(validation);
    const std::vector<CharacterValidationCamera> catalogue =
        CharacterAnatomyValidation::cameraViews();
    check(views.size() == catalogue.size() && views.size() == 11,
          "validation scene authors all 11 catalogue camera views");
    for (size_t i = 0; i < std::min(views.size(), catalogue.size()); ++i) {
        check(views[i].key == catalogue[i].key &&
                  views[i].focusRegion == catalogue[i].focusRegion &&
                  views[i].closeUp == catalogue[i].closeUp,
              "validation view matches catalogue entry: " + catalogue[i].key);
    }
    check(HumanAnatomyValidationProject::defaultViewFromDocument(validation) ==
              "three-quarter",
          "validation scene default view is three-quarter");
    check(HumanAnatomyValidationProject::poseFromDocument(validation) ==
              "neutral",
          "validation scene default pose is neutral");
    check(HumanAnatomyValidationProject::visualizationModeFromDocument(
              validation) == "complete",
          "validation scene default visualization mode is complete");
    const std::vector<std::string> poses =
        HumanAnatomyValidationProject::availablePosesFromDocument(validation);
    check(poses.size() == kPosePresetCount,
          "validation scene lists every demo pose preset");
    bool posesReachable = true;
    for (size_t i = 0; i < kPosePresetCount; ++i) {
        const PosePreset preset = static_cast<PosePreset>(i);
        const std::string key = posePresetKey(preset);
        if (std::find(poses.begin(), poses.end(), key) == poses.end())
            posesReachable = false;
        PosePreset parsed = PosePreset::Count;
        if (!posePresetFromKey(key.c_str(), parsed) || parsed != preset)
            posesReachable = false;
        // Exercise the real PosePresetCatalogue entry end to end.
        SkeletonPose pose;
        HandParameters left;
        HandParameters right;
        FacialParameters face;
        PosePresetCatalogue::apply(preset, pose, &left, &right, &face);
        bool finite = finiteVec3(pose.rootPosition) &&
                      finiteQuat(pose.rootRotation);
        for (size_t b = 0; b < kCharacterBoneCount; ++b) {
            if (!finiteQuat(pose.localRotations[b]) ||
                !finiteVec3(pose.localOffsets[b]))
                finite = false;
        }
        check(finite && left.valid() && right.valid() && face.valid(),
              "demo pose preset applies to finite valid anatomy state: " + key);
    }
    check(posesReachable,
          "every validation scene available pose is a valid core preset key");

    const std::string serialized = validation->serialize();
    SceneDocument reloaded;
    check(reloaded.deserialize(serialized, &error),
          "validation scene canonical JSON round-trips: " + error);
    check(reloaded.serialize() == serialized &&
              reloaded.contentHash() == validation->contentHash(),
          "validation scene serialization/content hash deterministic");
    check(serialized.find("\"anatomyValidation\"") != std::string::npos &&
              serialized.find("\"closeup-face\"") != std::string::npos &&
              serialized.find("\"anatomy\"") != std::string::npos,
          "serialized validation scene preserves anatomy views/profile");

    const SceneDocument* character = library.findByType("human-character");
    check(character != nullptr, "human-character scene document present");
    if (character) {
        check(character->validate(&error),
              "human-character scene validates: " + error);
        const geojson::Value* characterConfig =
            character->configObject("character");
        check(characterConfig &&
                  documentJsonMember(*characterConfig, "anatomy") != nullptr,
              "human-character scene authors explicit anatomy profile");
        CharacterDefinition definition;
        check(definition.fromJson(*characterConfig, &error) &&
                  definition.validate(&error),
              "human-character scene anatomy profile parses: " + error);
        check(HumanAnatomyValidationProject::validateDocumentViews(character,
                                                                   &error),
              "human-character scene carries matching validation metadata: " +
                  error);
        check(character->camera.valid &&
                  nearVec3(character->camera.position,
                           glm::vec3(3.60f, 1.50f, 0.90f)),
              "human-character camera preserved for legacy walk shot");
    }
    (void)catalogue;
}

void testValidationProject() {
    const RenderSettings defaults =
        HumanAnatomyValidationProject::defaultRenderSettings("logs/validation");
    check(defaults.width == 1280 && defaults.height == 720 &&
              defaults.outputMode == OutputMode::ImageSequence &&
              defaults.keepImageSequence &&
              defaults.imageFormat == ImageFormat::Png &&
              defaults.frameRangeAll && defaults.frameStart == -1 &&
              defaults.frameEnd == -1 && !defaults.audioEnabled &&
              defaults.qualityPreset == RenderQualityPreset::Custom,
          "validation still defaults are 1280x720 clean PNG sequence");
    check(defaults.videoPath == "human_anatomy_validation.mp4" &&
              defaults.outputDirectory == "logs/validation" &&
              defaults.manifestPath == "manifest.json",
          "validation still default output paths");
    check(defaults.overrideRaycastPixelSize == -1 &&
              defaults.overrideSdfMaxSteps == -1 &&
              defaults.overrideSdfSmokeSamples == -1 &&
              defaults.overrideShadowMaxSteps == -1 &&
              defaults.overrideVegetationRenderScalePercent == -1 &&
              defaults.overrideCloudRaymarchSteps == -1 &&
              defaults.overrideCloudLightSteps == -1 &&
              defaults.overrideReflections == -1 &&
              defaults.overrideRefractions == -1 &&
              defaults.overrideShadows == -1 &&
              defaults.overrideClouds == -1 &&
              defaults.overrideVegetation == -1 &&
              defaults.overrideRayMarching == -1,
          "validation still defaults preserve caller Maximum quality gates");

    const std::string scenePath = "assets/scenes/human-anatomy-validation.vkscene";
    const AnimationProject project =
        HumanAnatomyValidationProject::buildProject(scenePath, "", defaults);
    check(!project.sequences.empty(), "all-views validation project builds");
    if (project.sequences.empty()) return;
    check(project.name == "Human Anatomy Validation" &&
              project.sceneRecipe.sceneType == "referenced" &&
              project.sceneReferencePath().find(
                  "human-anatomy-validation.vkscene") != std::string::npos,
          "validation project identity and scene reference");
    bool hasAnatomyFeature = false;
    for (const std::string& feature : project.sceneRecipe.requiredFeatures) {
        if (feature == "character-anatomy") hasAnatomyFeature = true;
    }
    check(hasAnatomyFeature,
          "validation project recipe requires character-anatomy");
    AnimationClock clock;
    project.configureClock(clock);
    check(clock.frameCount() == 11,
          "all-views validation clock has 11 frames (one per view)");
    check(nearf(static_cast<float>(project.durationSeconds),
                11.0f / 30.0f, 1.0e-5f),
          "all-views validation project duration is 11/30 s");
    check(clock.frameDurationSeconds() > 1.0 / 30.0 - 1.0e-6 &&
              clock.frameDurationSeconds() < 1.0 / 30.0 + 1.0e-6,
          "validation project frame rate 30 FPS");

    const AnimationSequence& seq = project.sequences[0];
    check(seq.tracks.size() == 3 &&
              seq.findTrack("camera.position") &&
              seq.findTrack("camera.target") &&
              seq.findTrack("camera.fov"),
          "validation sequence tracks camera position/target/fov");
    check(seq.overlayLayers.empty(),
          "validation stills are clean without branding overlay");
    check(seq.camera.lookAtTargetActive && !seq.camera.showPath,
          "validation camera uses look-at without path overlay");
    check(seq.renderSettings.outputMode == OutputMode::ImageSequence &&
              seq.renderSettings.keepImageSequence,
          "validation sequence renders PNG image sequence");
    const std::vector<CharacterValidationCamera> views =
        CharacterAnatomyValidation::cameraViews();
    check(views.size() == 11, "catalogue has 11 validation views");
    for (size_t i = 0; i < views.size(); ++i) {
        const double t = static_cast<double>(i) / 30.0;
        AnimationValue posValue, targetValue, fovValue;
        check(seq.evaluateTrack("camera.position", t, posValue) &&
                  seq.evaluateTrack("camera.target", t, targetValue) &&
                  seq.evaluateTrack("camera.fov", t, fovValue),
              "validation frame evaluates camera tracks: " + views[i].key);
        check(nearVec3(posValue.vec3(), views[i].position, 1.0e-4f) &&
                  nearVec3(targetValue.vec3(), views[i].target, 1.0e-4f) &&
                  nearf(fovValue.component(0), views[i].fovDeg, 1.0e-4f),
              "validation frame camera matches catalogue view: " +
                  views[i].key);
        // View bounds: finite, valid distances/FOV and inside the 16 m scene.
        const glm::vec3 delta = views[i].target - views[i].position;
        const float distance = glm::length(delta);
        check(finiteVec3(views[i].position) && finiteVec3(views[i].target) &&
                  views[i].fovDeg >= 20.0f && views[i].fovDeg <= 45.0f &&
                  distance >= 0.35f && distance <= 4.0f,
              "validation view camera finite and in framing bounds: " +
                  views[i].key);
        check(std::abs(views[i].position.x) <= 8.0f &&
                  std::abs(views[i].position.z) <= 8.0f &&
                  views[i].position.y >= 0.05f && views[i].position.y <= 4.5f &&
                  views[i].target.y >= -0.1f && views[i].target.y <= 2.1f,
              "validation view camera stays inside scene/character bounds: " +
                  views[i].key);
        if (views[i].closeUp) {
            check(distance < 1.2f,
                  "close-up view frames the inspected region: " + views[i].key);
        } else {
            check(distance > 2.5f,
                  "full-body view keeps the whole figure in frame: " +
                      views[i].key);
        }
        const glm::quat orientation =
            HumanAnatomyValidationProject::lookAtOrientation(views[i].position,
                                                             views[i].target);
        const glm::vec3 forward =
            glm::normalize(orientation * glm::vec3(0.0f, 0.0f, -1.0f));
        check(finiteQuat(orientation) &&
                  glm::dot(forward, glm::normalize(delta)) > 0.999f,
              "validation view look-at orientation faces character: " +
                  views[i].key);
        check(CharacterAnatomyValidation::validateCamera(views[i]),
              "validation view validates with core helper: " + views[i].key);
    }

    std::string error;
    check(project.validate(&error),
          "all-views validation project validates: " + error);
    const std::string serialized = project.serialize();
    AnimationProject reopened;
    check(reopened.deserialize(serialized, &error),
          "all-views validation project deserializes: " + error);
    check(reopened.contentHash() == project.contentHash() &&
              reopened.serialize() == serialized,
          "all-views validation project deterministic round-trip");
    const AnimationProject again =
        HumanAnatomyValidationProject::buildProject(scenePath, "", defaults);
    check(again.serialize() == serialized,
          "validation project generation deterministic");

    // Single-view project (close-up face) produces exactly one frame.
    const AnimationProject faceProject =
        HumanAnatomyValidationProject::buildProject(scenePath, "closeup-face",
                                                    defaults);
    check(!faceProject.sequences.empty(),
          "single-view validation project builds");
    if (!faceProject.sequences.empty()) {
        AnimationClock faceClock;
        faceProject.configureClock(faceClock);
        check(faceClock.frameCount() == 1,
              "single-view validation clock has one frame");
        AnimationValue posValue, targetValue, fovValue;
        const CharacterValidationCamera* face =
            CharacterAnatomyValidation::findCamera("closeup-face");
        check(face != nullptr && faceProject.sequences[0].overlayLayers.empty() &&
                  faceProject.sequences[0].evaluateTrack("camera.position", 0.0,
                                                         posValue) &&
                  faceProject.sequences[0].evaluateTrack("camera.target", 0.0,
                                                         targetValue) &&
                  faceProject.sequences[0].evaluateTrack("camera.fov", 0.0,
                                                         fovValue) &&
                  nearVec3(posValue.vec3(), face->position) &&
                  nearVec3(targetValue.vec3(), face->target) &&
                  nearf(fovValue.component(0), face->fovDeg),
              "single-view project frames the requested closeup-face view");
        faceProject.validate(&error);
    }
    const AnimationProject unknown = HumanAnatomyValidationProject::buildProject(
        scenePath, "not-a-view", defaults);
    check(unknown.sequences.empty(),
          "unknown validation view key is rejected cleanly");
    check(HumanAnatomyValidationProject::isAutotestMode(
              "human_anatomy_validation") &&
              HumanAnatomyValidationProject::isAutotestMode(
                  "human-anatomy-validation") &&
              !HumanAnatomyValidationProject::isAutotestMode("human_walk"),
          "validation autotest mode aliases recognized");

    // Null-document metadata fallbacks keep editor/autotest usable.
    check(HumanAnatomyValidationProject::viewsFromDocument(nullptr).size() ==
              CharacterAnatomyValidation::cameraViews().size(),
          "missing document falls back to core validation cameras");
    check(HumanAnatomyValidationProject::defaultViewFromDocument(nullptr) ==
              "three-quarter",
          "missing document default view fallback");
    check(HumanAnatomyValidationProject::poseFromDocument(nullptr) == "neutral" &&
              HumanAnatomyValidationProject::visualizationModeFromDocument(
                  nullptr) == "complete",
          "missing document pose/mode fallback");
    check(HumanAnatomyValidationProject::availablePosesFromDocument(nullptr)
                  .size() == kPosePresetCount,
          "missing document available poses fallback");

    // Degenerate look-at and top-view look-at orientation robustness.
    check(finiteQuat(HumanAnatomyValidationProject::lookAtOrientation(
              glm::vec3(0.0f), glm::vec3(0.0f))),
          "degenerate look-at returns finite identity orientation");
    const CharacterValidationCamera* top =
        CharacterAnatomyValidation::findCamera("top");
    if (top) {
        const glm::quat orientation =
            HumanAnatomyValidationProject::lookAtOrientation(top->position,
                                                             top->target);
        const glm::vec3 forward =
            glm::normalize(orientation * glm::vec3(0.0f, 0.0f, -1.0f));
        check(finiteQuat(orientation) &&
                  glm::dot(forward,
                           glm::normalize(top->target - top->position)) >
                      0.999f,
              "top validation view look-at remains stable near vertical");
    }
}

}  // namespace

int main() {
    testValidationScenes();
    testValidationProject();
    std::cout << "human_anatomy_validation_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
