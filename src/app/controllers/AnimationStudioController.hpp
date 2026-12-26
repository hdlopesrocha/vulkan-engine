#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "src/core/animation/AnimationClock.hpp"
#include "src/core/animation/AnimationExportResumeInfo.hpp"
#include "src/core/animation/AnimationStudioDiagnostics.hpp"
#include "src/core/animation/AnimationStudioRenderState.hpp"
#include "src/core/animation/AnimationCommandRuntime.hpp"
#include "src/core/animation/AnimationProject.hpp"
#include "src/core/animation/OverlayLayer.hpp"
#include "src/geometry/sdf/types/SdfEffectConfig.hpp"
#include "src/core/animation/AnimationPropertyRegistry.hpp"
#include "src/app/controllers/AnimationEngineSnapshot.hpp"
#include "src/render/offline/ExportRecovery.hpp"
#include "src/render/offline/OfflineEncoder.hpp"
#include "src/render/offline/OfflineFrameCapture.hpp"
#include "src/render/offline/RenderManifest.hpp"
#include "src/ui/widgets/AnimationStudioUiHost.hpp"

class MyApp;
class AnimationAppSceneHost;
struct BrushEntry;

// Owns the live Animation Studio project/clock/registry and drives both
// interactive preview and the deterministic offline render pipeline. All
// Vulkan work stays on the main thread; encoding runs on OfflineEncoder's
// worker thread and two-stage MP4 conversion on a joined background thread.
class AnimationStudioController : public AnimationStudioUiHost {
public:
    using RenderState = AnimationStudioRenderState;
    using Diagnostics = AnimationStudioDiagnostics;

    AnimationStudioController();
    ~AnimationStudioController();

    AnimationStudioController(const AnimationStudioController&) = delete;
    AnimationStudioController& operator=(const AnimationStudioController&) = delete;

    void initialize(MyApp* app);
    void shutdown(bool deviceLost);

    // Project / model access for the widget.
    AnimationProject& project() { return project_; }
    const AnimationProject& project() const { return project_; }
    AnimationClock& clock() { return clock_; }
    const AnimationClock& clock() const { return clock_; }
    AnimationPropertyRegistry& registry() { return registry_; }
    const AnimationPropertyRegistry& registry() const { return registry_; }
    const MyApp* host() const { return app_; }

    // Command runtime / scene reconstruction (version 2 layers).
    AnimationCommandRuntime& commandRuntime() { return commandRuntime_; }
    const AnimationCommandRuntime& commandRuntime() const { return commandRuntime_; }
    AnimationAppSceneHost* sceneHost() { return appHost_.get(); }
    bool submitAnimationCommand(AnimationCommand command, std::string* error = nullptr);
    bool recordExternalAnimationCommand(AnimationCommand command, std::string* error = nullptr);
    bool executeAnimationCommand(AnimationCommand command, std::string* error = nullptr);
    bool executeAnimationCommandNow(AnimationCommand command, std::string* error = nullptr);
    bool applyLiveBrushCommand(const BrushEntry& entry, const glm::vec3& sweepStart,
                               int uiBrushIndex, std::string* error = nullptr);
    bool recordingEnabled() const;
    void setRecordingMode(AnimationRecordingMode mode);
    AnimationRecordingMode recordingMode() const { return commandRuntime_.recordingMode(); }
    bool validateProject(std::string* error = nullptr,
                         std::vector<std::string>* warnings = nullptr) const;
    bool rebuildFromRecipe(std::string* error = nullptr);
    bool exportPortableProject(const std::string& directory, std::string* error = nullptr);
    bool seekToFrameDeterministic(int64_t frame, std::string* error = nullptr);
    bool undoRuntimeCommand(std::string* error = nullptr);
    bool redoRuntimeCommand(std::string* error = nullptr);
    std::string runtimeStatus() const;
    bool renderCurrentFrame();
    bool renderFrameRange(int startFrame, int endFrame);

    void refreshPropertyRegistry();
    void refreshPropertyRegistryIfNeeded();

    // Preview playback controls.
    bool playing() const { return playing_; }
    bool previewEnabled() const { return previewEnabled_; }
    void play();
    void pause();
    void stop();
    void stepFrame(int delta);
    void goToFirstFrame();
    void goToLastFrame();
    void setCurrentFrame(int64_t frame);
    void setLooping(bool looping);
    void setPreviewEnabled(bool enabled);
    void configureClockForActiveSequence();

    // Called from MyApp::update.
    void beginInteractiveFrame(float wallDeltaSeconds);
    void applyInteractiveState();
    void pollBackgroundJobs();

    // Project file operations.
    bool saveProject(const std::string& path, std::string* error);
    bool loadProject(const std::string& path, std::string* error);
    void newProject();
    // Resolves the project's canonical `.vkscene` scene reference and asks
    // the SceneManager to load it when it differs from the active scene.
    std::string resolvedProjectScenePath(std::string* error = nullptr) const;
    bool requestProjectSceneLoad(std::string* error = nullptr);

    // Property/keyframe helpers used by the UI.
    bool currentPropertyValue(const std::string& propertyId, AnimationValue& out) const;
    int keyCurrentProperty(const std::string& propertyId, int64_t frame);

    // Audio import (waveform extraction through FFmpeg when available).
    bool importAudioFile(const std::string& path, std::string* error);
    void refreshAudioWaveforms();

    // Offline rendering / encoding.
    bool startRender();
    // Per-animation MP4 rendering: render one named sequence (local timeline,
    // own effect tracks/settings/output paths) or queue every sequence into
    // its own MP4. forceMp4 overrides the sequence output mode to MP4.
    bool startRenderSequence(int sequenceIndex, bool forceMp4 = true);
    bool startRenderAllSequences(bool forceMp4 = true);
    bool batchRenderActive() const { return batchRenderActive_; }
    void cancelRender();
    bool startEncodeCompletedSequence();
    // Resumable export API (UI -> controller): detect a previous incomplete
    // export from its manifest, resume from the first missing/invalid frame
    // (or re-encode MP4 when only encoding remains), or discard progress and
    // start fresh after explicit confirmation.
    AnimationExportResumeInfo exportResumeInfo() override;
    bool startResumeExport(std::string* error = nullptr) override;
    bool startRestartExport(std::string* error = nullptr) override;
    // Headless acceptance hooks (ESC-cancel path and deterministic MP4 encode
    // interruption) — no effect during normal interactive runs.
    void simulateEscapeKeyForTest(bool pressed) { testEscapeHeld_ = pressed; }
    void setEncodeCancelAfterFramesForTest(int frames) { encodeCancelAfterFrames_ = frames; }
    // Animation Studio effect presets (bullet/smoke cloud and particle physics)
    // create editable sequences with camera/effect tracks and MP4 output settings.
    bool addBulletAnimationSequence(std::string* error = nullptr);
    bool addParticlePhysicsSequence(std::string* error = nullptr);
    bool addWallDestructionSequence(std::string* error = nullptr);
    bool addRealBrickWallDestructionSequence(std::string* error = nullptr);
    bool driveOfflineFrame();
    bool renderActive() const;
    bool mp4Encoding() const;
    Diagnostics diagnostics() const;
    const std::string& statusMessage() const { return statusMessage_; }
    const std::string& lastErrorMessage() const { return renderError_; }
    bool ffmpegAvailable() const;
    bool animationCameraPose(glm::vec3& position, glm::quat& orientation) const override;
    bool animationCameraViewProjection(glm::mat4& viewProjection) const override;

    // Applies offline quality preset/overrides + debug pass to live Settings.
    void applyRenderSettingsOverrides(const RenderSettings& rs);
    // Exposed for deterministic unit/integration checks: evaluates and applies
    // animation at an arbitrary timestamp (local to active sequence).
    bool applyActiveSequenceAtTime(double localTimeSeconds, float sceneTimeSeconds);

private:
    struct RenderPlan {
        RenderSettings settings;
        std::string outputDirectory;
        std::string manifestPath;
        std::string videoPath;
        int startFrame = 0;
        int endFrame = -1;
        int totalFrames = 0;
        int effectiveSamples = 1;
        double shutterSeconds = 0.0;
        double frameDurationSeconds = 1.0 / 30.0;
        // -1 = combined project timeline; >=0 = one sequence rendered on its
        // own local timeline for per-animation MP4 export.
        int sequenceIndex = -1;
    };

    void syncProjectSceneIdentity();
    void configureRuntimeFromProject();
    bool ensureRuntimeConfigured(bool resetIfNeeded, std::string* error = nullptr);
    void ensureDefaultRecipeIsReferenced();
    void applyValues(const std::unordered_map<std::string, AnimationValue>& values);
    void applyAnimationEffects(const std::unordered_map<std::string, AnimationValue>& values);
    void syncWallDestructionRuntime(int sequenceIndex, double localTimeSeconds,
        const std::unordered_map<std::string, AnimationValue>& values);
    static void applyDestructionOverrides(SdfWallDestructionSettings& settings,
        const std::unordered_map<std::string, AnimationValue>& values);
    void syncRealBrickDestructionRuntime(int sequenceIndex, double localTimeSeconds,
        const std::unordered_map<std::string, AnimationValue>& values);
    static void applyMasonryDestructionOverrides(
        SdfMasonryWallDestructionSettings& settings,
        const std::unordered_map<std::string, AnimationValue>& values);
    void syncMatrixSphereRuntime(int sequenceIndex, double localTimeSeconds,
        const std::unordered_map<std::string, AnimationValue>& values);
    static void applyMatrixSphereOverrides(MatrixSphereSettings& settings,
        const std::unordered_map<std::string, AnimationValue>& values);
    RenderSettings sequenceMp4Settings(int sequenceIndex, bool forceMp4) const;
    RenderSettings activeRenderSettings() const;
    bool startRenderPlan(int sequenceIndex, RenderSettings settings);
    void continueBatchRenderIfIdle();
    void applyCameraValue(const std::unordered_map<std::string, AnimationValue>& values);
    void applyCameraFov(const std::unordered_map<std::string, AnimationValue>& values);
    void invalidatePreviewSnapshot();
    void restorePreviewSnapshot();
    void ensurePreviewSnapshot();
    RenderPlan buildRenderPlan(const RenderSettings& settings,
                               int sequenceIndex = -1) const;
    OfflineEncoder::Config buildEncoderConfig(const RenderPlan& plan) const;
    uint64_t computeRenderSettingsHash(const RenderSettings& settings) const;
    RenderManifest buildRenderManifestIdentity(const RenderPlan& plan) const;
    bool selectResumeTarget(int& sequenceIndex, RenderSettings& settings,
                            RenderPlan& plan, RenderManifest& identity,
                            ExportRecovery::Report* report = nullptr) const;
    bool setManifestMp4Complete(const std::string& manifestPath, bool complete);
    void invalidateResumeCache() const;
    bool prepareOutputFrame(int outputFrameIndex, double baseTime);
    bool submitNextSample(const RenderPlan& plan, int outputFrameIndex,
                          double baseTime, int sampleIndex);
    void prepareSampleState(double sampleTimeSeconds, int sampleIndex, int sampleCount);
    // Applies one sequence's tracks at its local time and refreshes the render
    // state without advancing host simulation time (used for both shots of a
    // crossfade dissolve).
    void applySequenceShot(int sequenceIndex, double localTime, double sampleTime);
    bool submitOfflineSamplePass(int outputFrameIndex, int outputOrdinal,
                                 int sampleIndex, int sampleCount,
                                 double timestampSeconds, uint32_t subpass,
                                 bool* cancelled, std::string* error);
    void markSampleSubmitted();
    void resetCrossfadeState();
    void pollCaptureIntoEncoder();
    bool submitCompletedFrameToEncoder(const OfflineFrameCapture::CompletedFrame& frame,
                                       const std::function<bool()>& shouldCancel,
                                       std::string* error);
    void drainCaptureDiscard();
    void restoreInteractiveSession();
    void finishRenderSuccess(const RenderPlan& plan);
    void failRender(const std::string& error);
    void launchStage2Encode(const RenderSettings& settings,
                            const std::vector<std::string>& files,
                            double timelineStartSeconds);
    void writeMp4ExportStats(const std::string& videoPath);
    std::vector<std::string> collectSequenceFiles(const RenderManifest& manifest,
                                                  int startFrame, int endFrame,
                                                  std::string* error) const;
    void logProgressIfNeeded();
    void addConstEffectTrack(AnimationSequence& seq, const std::string& id,
                             const std::string& displayName,
                             const AnimationValue& value);
    std::string uniqueSequenceName(const std::string& baseName) const;

    MyApp* app_ = nullptr;
    AnimationProject project_;
    std::unique_ptr<AnimationAppSceneHost> appHost_;
    AnimationCommandRuntime commandRuntime_;
    bool runtimeWasReset_ = false;
    std::string projectBaseDirectory_;
    uint64_t nextLiveBrushNumber_ = 1;
    std::map<int, std::string> liveBrushIds_;
    std::map<std::string, std::string> recordedBrushJson_;
    bool runtimeRebuilding_ = false;
    AnimationClock clock_;
    AnimationPropertyRegistry registry_;
    bool playing_ = false;
    bool previewEnabled_ = false;
    std::unique_ptr<AnimationEngineSnapshot> previewSnapshot_;
    int64_t lastTimeOfDayValue_ = -1;
    int64_t lastSeasonValue_ = -1;
    int64_t lastWeatherPresetValue_ = -1;

    // Registry refresh cache.
    const void* registryScenePtr_ = nullptr;
    size_t registryLightCount_ = 0;
    size_t registryLayerCount_ = 0;
    size_t registryProceduralCount_ = 0;

    // Offline render state.
    RenderState renderState_ = RenderState::Idle;
    bool offlineSessionActive_ = false;
    bool offlineFrameSlotPrimed_ = false;
    bool returnFrameConsumed_ = false;
    RenderPlan activePlan_{};
    std::unique_ptr<OfflineFrameCapture> capture_;
    std::unique_ptr<OfflineEncoder> encoder_;
    std::unique_ptr<AnimationEngineSnapshot> renderSnapshot_;
    RenderManifest initialManifest_;
    bool initialManifestValid_ = false;
    bool skipCompletedFrames_ = false;
    int nextExportOrdinal_ = 0;
    int nextSampleIndex_ = 0;
    bool renderCancelRequested_ = false;
    bool effectConfigApplied_ = false;
    SdfSmokeConfig appliedSmoke_{};
    SdfBulletConfig appliedBullet_{};
    std::vector<int> batchSequenceQueue_;
    bool batchForceMp4_ = true;
    bool batchRenderActive_ = false;
    // Crossfade dissolve state: 0 idle, 1 render outgoing shot, 2 outgoing
    // submitted (waiting readback copy), 3 render incoming shot, 4 incoming
    // submitted (waiting blend/queue to encoder).
    int crossfadeStage_ = 0;
    int crossfadeSeqA_ = 0;
    int crossfadeSeqB_ = 0;
    uint32_t crossfadeOutputFrameIndex_ = 0;
    uint32_t crossfadeOutputOrdinal_ = 0;
    uint32_t crossfadeSampleIndex_ = 0;
    uint32_t crossfadeSampleCount_ = 1;
    double crossfadeBaseTime_ = 0.0;
    double crossfadeSampleTime_ = 0.0;
    double crossfadeLocalA_ = 0.0;
    double crossfadeLocalB_ = 0.0;
    double crossfadeWeightB_ = 0.0;
    std::vector<uint8_t> crossfadeFirstPixels_;
    bool baseSimPreparedForOrdinal_ = false;
    int baseSimOrdinal_ = -1;
    double lastFrameBaseTime_ = 0.0;
    double lastPreparedSampleTimestamp_ = 0.0;
    std::string renderError_;
    std::string statusMessage_;
    std::string lastOutputDirectory_;
    std::string lastManifestPath_;
    std::string lastVideoPath_;
    // Resume detection cache (manifest path + mtime/size + project identity).
    mutable std::string resumeCacheKey_;
    mutable bool resumeCacheValid_ = false;
    mutable AnimationExportResumeInfo resumeCacheInfo_;
    bool testEscapeHeld_ = false;
    int encodeCancelAfterFrames_ = 0;
    uint64_t submittedOutputFrames_ = 0;
    uint64_t skippedOutputFrames_ = 0;
    uint64_t completedOutputFrames_ = 0;
    uint64_t lastEncodedFrames_ = 0;
    uint64_t lastManifestCompleted_ = 0;
    uint32_t lastQueueCapacity_ = 0;
    double lastConversionSeconds_ = 0.0;
    uint64_t failedOutputFrames_ = 0;
    double lastRenderSeconds_ = 0.0;
    double lastReadbackSeconds_ = 0.0;
    double lastEncodeSeconds_ = 0.0;
    int evaluatedSequenceIndex_ = 0;
    double lastEvaluationTimeSeconds_ = 0.0;
    std::chrono::steady_clock::time_point renderStartTime_{};
    std::chrono::steady_clock::time_point encodeStartTime_{};
    std::chrono::steady_clock::time_point lastProgressLogTime_{};
    int lastLoggedFrame_ = -1;

    // Background two-stage MP4 encode thread.
    std::thread encodeThread_;
    std::atomic<bool> encodeThreadRunning_{false};
    std::atomic<bool> encodeThreadCancel_{false};
    std::atomic<bool> encodeThreadOk_{true};
    std::atomic<int> encodeProgress_{0};
    std::atomic<int> encodeTotal_{0};
    mutable std::mutex encodeErrorMutex_;
    std::string encodeError_;
    std::vector<std::string> encodeThreadFiles_;
};
