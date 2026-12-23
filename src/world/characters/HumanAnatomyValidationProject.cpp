#include "src/world/characters/HumanAnatomyValidationProject.hpp"

#include <algorithm>
#include <cmath>
#include <set>

#include <glm/gtc/quaternion.hpp>

#include "src/core/animation/AnimationSequence.hpp"
#include "src/core/animation/AnimationTrack.hpp"
#include "src/core/animation/AnimationValue.hpp"
#include "src/core/character/CharacterAnatomyValidation.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/PosePreset.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"

namespace {

const geojson::Value* validationConfig(const SceneDocument* document) {
    if (!document) return nullptr;
    const geojson::Value* value =
        documentJsonMember(document->sceneConfiguration, "anatomyValidation");
    return value && value->isObject() ? value : nullptr;
}

bool readNumber(const geojson::Value& object, const char* key, float& out) {
    double value = 0.0;
    if (!documentJsonReadNumber(object, key, value)) return false;
    out = static_cast<float>(value);
    return true;
}

bool viewsMatch(const CharacterValidationCamera& a,
                const CharacterValidationCamera& b) {
    auto close = [](float x, float y) {
        return std::abs(x - y) <= 1.0e-4f;
    };
    return a.key == b.key && a.displayName == b.displayName &&
           glm::length(a.position - b.position) <= 1.0e-4f &&
           glm::length(a.target - b.target) <= 1.0e-4f &&
           close(a.fovDeg, b.fovDeg) && a.focusRegion == b.focusRegion &&
           a.closeUp == b.closeUp;
}

}  // namespace

bool HumanAnatomyValidationProject::isAutotestMode(const std::string& mode) {
    return mode == "human_anatomy_validation" ||
           mode == "human-anatomy-validation" || mode == "human_anatomy";
}

std::vector<CharacterValidationCamera>
HumanAnatomyValidationProject::viewsFromDocument(const SceneDocument* document) {
    const std::vector<CharacterValidationCamera> fallback =
        CharacterAnatomyValidation::cameraViews();
    const geojson::Value* config = validationConfig(document);
    if (!config) return fallback;
    const geojson::Value* views = documentJsonMember(*config, "views");
    if (!views || !views->isArray()) return fallback;
    std::vector<CharacterValidationCamera> out;
    for (const geojson::Value& node : views->array) {
        if (!node.isObject()) continue;
        CharacterValidationCamera camera;
        if (!documentJsonReadString(node, "key", camera.key) ||
            camera.key.empty())
            continue;
        if (!documentJsonReadString(node, "displayName", camera.displayName) ||
            camera.displayName.empty())
            camera.displayName = camera.key;
        if (!documentJsonReadVec3(documentJsonMember(node, "position"),
                                  camera.position))
            continue;
        if (!documentJsonReadVec3(documentJsonMember(node, "target"),
                                  camera.target))
            continue;
        readNumber(node, "fovDeg", camera.fovDeg);
        std::string focus;
        CharacterRegion region = CharacterRegion::Thorax;
        if (documentJsonReadString(node, "focusRegion", focus) &&
            characterRegionFromId(focus.c_str(), region)) {
            camera.focusRegion = region;
        }
        bool closeUp = false;
        if (documentJsonReadBool(node, "closeUp", closeUp))
            camera.closeUp = closeUp;
        if (!CharacterAnatomyValidation::validateCamera(camera)) continue;
        out.push_back(std::move(camera));
    }
    return out.empty() ? fallback : out;
}

std::string HumanAnatomyValidationProject::defaultViewFromDocument(
    const SceneDocument* document) {
    const std::vector<CharacterValidationCamera> views =
        viewsFromDocument(document);
    std::string key;
    if (const geojson::Value* config = validationConfig(document)) {
        documentJsonReadString(*config, "defaultView", key);
    }
    if (!key.empty()) {
        for (const CharacterValidationCamera& view : views) {
            if (view.key == key) return key;
        }
    }
    for (const CharacterValidationCamera& view : views) {
        if (view.key == kDefaultViewKey) return view.key;
    }
    return views.empty() ? std::string(kDefaultViewKey) : views.front().key;
}

std::string HumanAnatomyValidationProject::poseFromDocument(
    const SceneDocument* document) {
    std::string key;
    if (const geojson::Value* config = validationConfig(document)) {
        documentJsonReadString(*config, "pose", key);
    }
    PosePreset preset;
    if (!key.empty() && posePresetFromKey(key.c_str(), preset))
        return posePresetKey(preset);
    PosePreset fallback;
    if (posePresetFromKey(kDefaultPoseKey, fallback))
        return posePresetKey(fallback);
    return "neutral";
}

std::string HumanAnatomyValidationProject::visualizationModeFromDocument(
    const SceneDocument* document) {
    std::string key;
    if (const geojson::Value* config = validationConfig(document)) {
        documentJsonReadString(*config, "visualizationMode", key);
    }
    CharacterVisualizationMode mode;
    if (!key.empty() && characterVisualizationModeFromKey(key.c_str(), mode))
        return characterVisualizationModeKey(mode);
    return characterVisualizationModeKey(CharacterVisualizationMode::Complete);
}

std::vector<std::string>
HumanAnatomyValidationProject::availablePosesFromDocument(
    const SceneDocument* document) {
    std::vector<std::string> poses;
    const geojson::Value* config = validationConfig(document);
    if (config) {
        if (const geojson::Value* array =
                documentJsonMember(*config, "availablePoses");
            array && array->isArray()) {
            for (const geojson::Value& entry : array->array) {
                if (entry.type != geojson::Value::Type::String) continue;
                PosePreset preset;
                if (!posePresetFromKey(entry.string.c_str(), preset)) continue;
                const std::string key = posePresetKey(preset);
                if (std::find(poses.begin(), poses.end(), key) == poses.end())
                    poses.push_back(key);
            }
        }
    }
    if (!poses.empty()) return poses;
    for (size_t i = 0; i < kPosePresetCount; ++i)
        poses.emplace_back(posePresetKey(static_cast<PosePreset>(i)));
    return poses;
}

bool HumanAnatomyValidationProject::validateDocumentViews(
    const SceneDocument* document, std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!document) return fail("missing scene document");
    const geojson::Value* config = validationConfig(document);
    if (!config) return fail("missing sceneConfiguration.anatomyValidation");
    const geojson::Value* views = documentJsonMember(*config, "views");
    if (!views || !views->isArray()) return fail("anatomyValidation.views missing");
    const std::vector<CharacterValidationCamera> parsed =
        viewsFromDocument(document);
    const std::vector<CharacterValidationCamera> expected =
        CharacterAnatomyValidation::cameraViews();
    if (parsed.size() != expected.size())
        return fail("anatomyValidation.views count mismatch");
    if (views->array.size() != expected.size())
        return fail("anatomyValidation.views has invalid entries");
    std::set<std::string> keys;
    for (size_t i = 0; i < expected.size(); ++i) {
        if (!keys.insert(parsed[i].key).second)
            return fail("duplicate validation view key: " + parsed[i].key);
        if (!viewsMatch(parsed[i], expected[i]))
            return fail("validation view differs from catalogue: " +
                        expected[i].key);
    }
    const std::string defaultKey = defaultViewFromDocument(document);
    if (keys.count(defaultKey) == 0)
        return fail("anatomyValidation.defaultView not in views: " + defaultKey);
    for (const CharacterValidationCamera& view : parsed) {
        if (!CharacterAnatomyValidation::validateCamera(view, error))
            return false;
    }
    return true;
}

glm::quat HumanAnatomyValidationProject::lookAtOrientation(
    const glm::vec3& position, const glm::vec3& target) {
    glm::vec3 forward = target - position;
    if (glm::dot(forward, forward) < 1.0e-10f)
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    forward = glm::normalize(forward);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    glm::vec3 right = glm::cross(forward, up);
    if (glm::dot(right, right) < 1.0e-8f)
        right = glm::cross(forward, glm::vec3(0.0f, 0.0f, 1.0f));
    if (glm::dot(right, right) < 1.0e-8f)
        right = glm::vec3(1.0f, 0.0f, 0.0f);
    right = glm::normalize(right);
    const glm::vec3 correctedUp = glm::cross(right, forward);
    const glm::mat3 basis(right, correctedUp, -forward);
    return glm::normalize(glm::quat_cast(basis));
}

RenderSettings HumanAnatomyValidationProject::defaultRenderSettings(
    const std::string& outputDirectory) {
    RenderSettings rs;
    rs.width = 1280;
    rs.height = 720;
    rs.outputDirectory = outputDirectory;
    rs.manifestPath = "manifest.json";
    rs.videoPath = kVideoFileName;
    rs.outputMode = OutputMode::ImageSequence;
    rs.streamingEncode = false;
    rs.keepImageSequence = true;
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

AnimationProject HumanAnatomyValidationProject::buildProject(
    const std::string& scenePath, const std::string& viewKey,
    const RenderSettings& renderSettings) {
    std::vector<CharacterValidationCamera> selected;
    if (viewKey.empty()) {
        selected = CharacterAnatomyValidation::cameraViews();
    } else {
        const CharacterValidationCamera* view =
            CharacterAnatomyValidation::findCamera(viewKey.c_str());
        if (!view) return AnimationProject{};
        selected.push_back(*view);
    }
    if (selected.empty()) return AnimationProject{};
    for (const CharacterValidationCamera& view : selected) {
        if (!CharacterAnatomyValidation::validateCamera(view)) return AnimationProject{};
    }

    AnimationProject project;
    project.name = "Human Anatomy Validation";
    project.description =
        "Deterministic anatomy inspection stills: one PNG frame per standard "
        "validation view (front/back/left/right/three-quarter/top/face/hand/"
        "foot close-ups) from the Human Character Studio multilayer anatomy "
        "implementation, clean without branding overlay.";
    project.sceneRecipe.sceneType = "referenced";
    project.sceneRecipe.sceneName = kSceneTitle;
    project.sceneRecipe.requiredFeatures = {
        "scene-document-v1", "sdf", "raymarch", "dynamic-sdf", "character",
        "human-character", "character-anatomy", "human-anatomy-validation"};
    project.setSceneReference(scenePath, kSceneTitle, 0, "referenced");
    project.setFrameRate(static_cast<double>(kFrameRate));
    const int viewCount = static_cast<int>(selected.size());
    project.durationSeconds =
        static_cast<double>(viewCount) / static_cast<double>(kFrameRate);
    project.ensureDefaultSequence();
    AnimationSequence& seq = project.sequences[0];
    seq.name = viewCount == 1 ? "Validation View" : "Validation Views";
    seq.durationSeconds = project.durationSeconds;
    seq.transition.type = SequenceTransition::Type::Cut;
    // Inspection stills are authored clean: no branding/video overlay.
    seq.overlayLayers.clear();
    seq.renderSettings = renderSettings;
    project.renderSettings = renderSettings;
    seq.camera.lookAtTargetActive = true;
    seq.camera.showPath = false;
    seq.camera.defaultFovDegrees = selected.front().fovDeg;

    // Ensure all tracks first so cached pointers are not invalidated by the
    // sequence track vector reallocating.
    seq.ensureTrack("camera.position", InterpolationMode::Constant);
    seq.ensureTrack("camera.target", InterpolationMode::Constant);
    seq.ensureTrack("camera.fov", InterpolationMode::Constant);
    AnimationTrack* position = seq.findTrack("camera.position");
    AnimationTrack* target = seq.findTrack("camera.target");
    AnimationTrack* fov = seq.findTrack("camera.fov");
    if (!position || !target || !fov) return AnimationProject{};
    position->displayName = "Camera Position";
    target->displayName = "Camera Target";
    fov->displayName = "Camera FOV";
    for (int i = 0; i < viewCount; ++i) {
        const double time = static_cast<double>(i) /
                            static_cast<double>(kFrameRate);
        const CharacterValidationCamera& view =
            selected[static_cast<size_t>(i)];
        position->addKeyframe(time, AnimationValue::fromVec3(view.position),
                              InterpolationMode::Constant);
        target->addKeyframe(time, AnimationValue::fromVec3(view.target),
                            InterpolationMode::Constant);
        fov->addKeyframe(time, AnimationValue::fromFloat(view.fovDeg),
                         InterpolationMode::Constant);
    }
    project.activeSequenceIndex = 0;
    project.syncSceneSourceMetadata();
    return project;
}
