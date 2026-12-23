#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/animation/AnimationProject.hpp"
#include "src/core/animation/RenderSettings.hpp"
#include "src/core/character/CharacterValidationCamera.hpp"

class SceneDocument;

// CPU-only builder and metadata reader for the dedicated anatomy validation
// scene (`assets/scenes/human-anatomy-validation.vkscene`) and its still-frame
// inspection project. The project renders every standard validation view
// (front/back/left/right/three-quarter/top/face/hands/feet close-ups) as one
// PNG frame each, clean (no branding overlay), with deterministic constant
// per-frame camera position/target/FOV tracks. A single requested view key
// produces a one-frame project; an empty key produces all catalogue views in
// catalogue order. `VULKAN_ANIMATION_PREVIEW_FRAME=<n>` selects a frame/view.
class HumanAnatomyValidationProject {
public:
    static constexpr const char* kSceneTypeId = "human-anatomy-validation";
    static constexpr const char* kSceneFileName =
        "human-anatomy-validation.vkscene";
    static constexpr const char* kSceneTitle = "Human Anatomy Validation";
    static constexpr const char* kProjectFileName =
        "human_anatomy_validation.vkanim";
    static constexpr const char* kVideoFileName =
        "human_anatomy_validation.mp4";
    static constexpr int kFrameRate = 30;
    static constexpr const char* kDefaultViewKey = "three-quarter";
    static constexpr const char* kDefaultPoseKey = "neutral";

    // Autotest mode aliases accepted by VULKAN_ANIMATION_AUTOTEST.
    static bool isAutotestMode(const std::string& mode);

    // Scene metadata readers (`sceneConfiguration.anatomyValidation`). Missing
    // or malformed metadata falls back to the core CharacterAnatomyValidation
    // catalogue / default standing pose.
    static std::vector<CharacterValidationCamera> viewsFromDocument(
        const SceneDocument* document);
    static std::string defaultViewFromDocument(const SceneDocument* document);
    static std::string poseFromDocument(const SceneDocument* document);
    static std::string visualizationModeFromDocument(
        const SceneDocument* document);
    static std::vector<std::string> availablePosesFromDocument(
        const SceneDocument* document);

    // True when every document view matches the core catalogue and validates
    // (finite pose/FOV, position distinct from target, known focus region).
    static bool validateDocumentViews(const SceneDocument* document,
                                      std::string* error = nullptr);

    // Builds the deterministic one-frame-per-view inspection project.
    // `viewKey` is empty for all catalogue views or a catalogue key for one
    // view. Returns an empty project when the key is unknown or invalid.
    static AnimationProject buildProject(const std::string& scenePath,
                                         const std::string& viewKey,
                                         const RenderSettings& renderSettings);

    // Convenience ImageSequence PNG / keepImageSequence / full-range settings
    // (audio off, Custom quality with -1 overrides, caller Maximum preserved).
    static RenderSettings defaultRenderSettings(
        const std::string& outputDirectory = "output/animations");

    // Camera look-at orientation used by both the validation project tracks
    // and the interactive validation-view camera hook.
    static glm::quat lookAtOrientation(const glm::vec3& position,
                                       const glm::vec3& target);
};
