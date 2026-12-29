#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/animation/AnimationProject.hpp"
#include "src/core/voice/SpeechTiming.hpp"

class SceneDocument;

// CPU-only Animation Studio project builder for the Brush Showcase cinematic.
//
// The project is a deterministic ~23 s / 30 FPS / 700 frame shot built from
// the authored assets/scenes/brush-showcase.vkscene landscape (the exact
// duration is derived from the measured narration WAV durations). Its command
// log contains real CreateBrush / SetBrushOperation / SetBrushFalloff /
// SetBrushMaterial / MoveBrush / RotateBrush / ScaleBrush / ApplyBrush /
// RemoveBrush records that sculpt, weather, carve, paint and detail the live
// octree through the existing Animation Studio runtime. Continuous properties
// drive the camera, environment, warm final lighting and the engine's real SDF
// brush preview (brush.preview.*). Timed text overlays provide short in-video
// captions, while audioTracks and speechTracks carry the measured WAV/voice
// assets synthesized once by the existing anatomical builtin formant provider.
//
// The builder depends only on CPU document/animation/geometry types so it can
// be tested without Vulkan or the app.
class BrushShowcaseProject {
public:
    static constexpr int kFrameRate = 30;
    static constexpr int kDefaultWidth = 1920;
    static constexpr int kDefaultHeight = 1080;
    static constexpr const char* kProjectFileName = "brush_showcase.vkanim";
    static constexpr const char* kVideoFileName = "brush_showcase.mp4";
    static constexpr const char* kSrtFileName = "brush_showcase.srt";
    static constexpr const char* kSceneFileName = "brush-showcase.vkscene";
    static constexpr const char* kSceneTypeId = "brush-showcase";
    static constexpr const char* kSceneTitle = "Brush Showcase Landscape";
    static constexpr const char* kProjectName =
        "Brush Showcase \xE2\x80\x94 One Valley, Real Strokes";
    static constexpr const char* kSequenceName =
        "One Valley, Many Strokes";
    static constexpr const char* kNarrationManifestPath =
        "assets/animations/brush_showcase/voice/narration_manifest.json";
    static constexpr const char* kVoiceProfileId =
        "voice.brush_showcase_narrator";
    static constexpr double kLeadInSeconds = 1.8;
    static constexpr double kSegmentGapSeconds = 0.55;
    static constexpr double kTailSeconds = 2.6;

    struct NarrationSegment {
        std::string id;
        std::string section;
        std::string caption;
        std::string captionLine2;
        std::string text;
        std::string expression;
        std::string expressionKey;
        std::string wavPath;
        std::string timingPath;
        std::string provider;
        double durationSeconds = 0.0;
        int sampleRate = 48000;
        uint64_t pcmSamples = 0;
        SpeechTiming timing;
    };

    struct NarrationManifest {
        std::string format;
        std::string provider;
        std::string voiceProfileId;
        std::string voiceProfilePath;
        double totalSpeechSeconds = 0.0;
        std::vector<NarrationSegment> segments;
    };

    struct SectionTiming {
        std::string id;
        std::string section;
        std::string caption;
        std::string captionLine2;
        std::string text;
        std::string expression;
        std::string wavPath;
        double speechStartSeconds = 0.0;
        double speechEndSeconds = 0.0;
        double durationSeconds = 0.0;
    };

    struct Schedule {
        double durationSeconds = 0.0;
        int frameCount = 0;
        double totalSpeechSeconds = 0.0;
        std::vector<SectionTiming> sections;
    };

    // Loads and validates the generated narration manifest plus each measured
    // timing JSON. Fails if any WAV/timing reference is missing or if the
    // provider is not the anatomical builtin.
    static bool loadNarrationManifest(const std::string& manifestPath,
                                      NarrationManifest& out,
                                      std::string* error = nullptr);

    // Builds the frame-aligned timeline from the measured segment durations.
    static Schedule computeSchedule(const NarrationManifest& manifest);

    // Builds the project from an already loaded manifest. `document` supplies
    // the scene recipe copied into the project; `scenePath` is stored as the
    // canonical scene reference and `manifestPath` as the narration asset.
    static AnimationProject buildProject(
        const std::string& scenePath, const SceneDocument* document,
        const RenderSettings& settings, const NarrationManifest& manifest,
        const std::string& manifestPath = kNarrationManifestPath);

    // Loads the narration manifest from disk and builds the project.
    static AnimationProject buildProjectFromAssets(
        const std::string& scenePath, const SceneDocument* document,
        const RenderSettings& settings,
        const std::string& manifestPath = kNarrationManifestPath,
        std::string* error = nullptr);

    // 1920x1080 30 FPS H.264 MP4 with AAC audio enabled, Custom quality and
    // -1 overrides so the caller's Maximum graphics preset is preserved.
    static RenderSettings defaultRenderSettings(
        const std::string& outputDirectory = "output/animations");

    // Autotest mode aliases accepted by VULKAN_ANIMATION_AUTOTEST.
    static bool isAutotestMode(const std::string& mode);

    // Complete narration SRT generated from the SpeechTrack clips (full
    // spoken sentences, never the short in-video captions).
    static std::string buildSrt(const AnimationProject& project);
    static bool writeSrt(const AnimationProject& project,
                         const std::string& path,
                         std::string* error = nullptr);
};
