#pragma once

#include <span>
#include <string>

#include <glm/glm.hpp>

#include "src/core/animation/AnimationProject.hpp"

class SceneDocument;

// CPU-only Animation Studio project builder for the final Clothes Lab
// cinematic. Canonical primary deliverable is exactly 4.0 s (120 frames at
// 30 FPS, 1280x720 H.264 by default); an optional clearly-labeled 8.0 s
// extended edit (240 frames) is also available. The project references
// assets/scenes/clothes-lab-showcase.vkscene and drives camera framing while
// the Clothes Lab runtime deterministically applies real outfit, material,
// layer and locomotion-pose states from scene time (no pre-recorded footage).
class ClothesLabShowcaseProject {
public:
    static constexpr double kDurationSeconds = 4.0;
    static constexpr int kFrameRate = 30;
    static constexpr int kFrameCount = 120;
    static constexpr double kExtendedDurationSeconds = 8.0;
    static constexpr int kExtendedFrameCount = 240;
    static constexpr int kDefaultWidth = 1280;
    static constexpr int kDefaultHeight = 720;
    static constexpr const char* kProjectFileName =
        "clothes_lab_showcase_4s.vkanim";
    static constexpr const char* kVideoFileName =
        "clothes_lab_showcase_4s.mp4";
    static constexpr const char* kExtendedProjectFileName =
        "clothes_lab_showcase_8s.vkanim";
    static constexpr const char* kExtendedVideoFileName =
        "clothes_lab_showcase_8s.mp4";
    static constexpr const char* kSceneFileName =
        "clothes-lab-showcase.vkscene";
    static constexpr const char* kSceneTypeId = "clothes-lab-showcase";
    static constexpr const char* kSceneTitle = "Clothes Lab Showcase";
    static constexpr const char* kProjectName =
        "Clothes Lab \xE2\x80\x94 Four-Second Clothing Showcase";
    static constexpr const char* kExtendedProjectName =
        "Clothes Lab \xE2\x80\x94 Extended Clothing Showcase";
    static constexpr const char* kSequenceName = "Four Second Showcase";
    static constexpr const char* kExtendedSequenceName =
        "Extended Showcase";

    struct CameraKey {
        double timeSeconds = 0.0;
        glm::vec3 value{0.0f};
    };

    static std::span<const CameraKey> positionKeys(bool extended = false);
    static std::span<const CameraKey> targetKeys(bool extended = false);
    static std::span<const CameraKey> fovKeys(bool extended = false);

    static AnimationProject buildProject(const std::string& scenePath,
                                         const SceneDocument* document,
                                         const RenderSettings& settings,
                                         bool extended = false);
    static RenderSettings defaultRenderSettings(
        const std::string& outputDirectory = "output/animations",
        bool extended = false);
    static bool isAutotestMode(const std::string& mode);
    static bool isExtendedMode(const std::string& mode);
};
