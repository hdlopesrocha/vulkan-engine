#pragma once

#include <span>
#include <string>

#include <glm/glm.hpp>

#include "src/core/animation/AnimationProject.hpp"

class SceneDocument;

// CPU-only Animation Studio project builder for the Madeira river cinematic.
//
// The project is a deterministic 8 s / 30 FPS / 240-frame shot that starts high
// over the Atlantic south of Madeira, glides/zooms north into the Ribeira da
// Janela valley (UTM 28N -> scene metres, +X east, +Z south) and descends
// along the river through the OSM laurisilva before finishing low in the
// forested valley. It references assets/scenes/madeira-river-cinematic.vkscene,
// copies its scene recipe, keeps every sequence's bottom-left green-keyed
// 480 px branding banner, disables audio and uses Custom quality settings with
// -1 overrides so the caller's Maximum graphics preset is preserved.
//
// The builder depends only on CPU document/animation types so it can be
// exercised by tests/madeira_cinematic_test.cpp without Vulkan or the app.
class MadeiraCinematicProject {
public:
    static constexpr double kDurationSeconds = 8.0;
    static constexpr int kFrameRate = 30;
    static constexpr int kFrameCount = 240;
    static constexpr int kDefaultWidth = 1920;
    static constexpr int kDefaultHeight = 1080;

    static constexpr const char* kProjectFileName =
        "madeira_river_cinematic.vkanim";
    static constexpr const char* kVideoFileName =
        "madeira_river_cinematic_banner.mp4";
    static constexpr const char* kSceneFileName =
        "madeira-river-cinematic.vkscene";
    static constexpr const char* kSceneTypeId = "madeira-river-cinematic";
    static constexpr const char* kSceneTitle = "Madeira River Cinematic";
    static constexpr const char* kProjectName =
        "Madeira \xE2\x80\x94 River Valley Cinematic";
    static constexpr const char* kSequenceName = "Ribeira da Janela Descent";

    struct CameraKey {
        double timeSeconds = 0.0;
        glm::vec3 value{0.0f};
    };

    // Editable source keys of the Catmull-Rom position/target paths and the
    // linear FOV/roll tracks. World units are metres; +X east, +Z south.
    static std::span<const CameraKey> positionKeys();
    static std::span<const CameraKey> targetKeys();
    static std::span<const CameraKey> fovKeys();
    static std::span<const CameraKey> rollKeys();

    // Builds the project. `document` supplies the scene recipe (world size,
    // chunk size, seed, configuration blocks, dynamic layers, assets and
    // required features); `scenePath` is stored as the canonical scene
    // reference. `settings` is copied into the project and the single
    // sequence (including output directory/video path and preview overrides).
    static AnimationProject buildProject(const std::string& scenePath,
                                         const SceneDocument* document,
                                         const RenderSettings& settings);

    // Convenience defaults for 1920x1080 H.264 MP4 H.264 with audio off,
    // Custom quality and -1 overrides (caller Maximum preset preserved).
    static RenderSettings defaultRenderSettings(
        const std::string& outputDirectory = "output/animations");

    // Autotest mode aliases accepted by VULKAN_ANIMATION_AUTOTEST
    // (madeira_river / madeira-river / madeira_cinematic / madeira-cinematic).
    static bool isAutotestMode(const std::string& mode);

    // Readiness predicate used by the headless autotest before recording: a
    // scene with no scene-forest layers is ready; otherwise the forest is
    // settled when the late-binding drain bumped its revision or every
    // canonical layer already carries its foliage/impostor asset (synchronous
    // build path).
    static bool sceneForestSettled(bool anyForestLayer, bool allAttached,
                                   uint64_t sceneForestRevision);
};
