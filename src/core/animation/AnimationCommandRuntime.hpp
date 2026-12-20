#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/animation/AnimationCommandLog.hpp"
#include "src/core/animation/AnimationCommandRegistry.hpp"
#include "src/core/animation/AnimationLogicalCheckpoint.hpp"
#include "src/core/animation/AnimationRecordingMode.hpp"
#include "src/core/animation/AnimationSceneHost.hpp"
#include "src/core/animation/AnimationSimulationRuntime.hpp"

// Deterministic command playback/replay engine. Commands execute exactly once
// when their time is crossed; seeking backwards/forwards resets to the Scene
// Recipe and replays commands deterministically. Simulation advances in fixed
// steps and checkpoints contain logical metadata only.
class AnimationCommandRuntime {
public:
    AnimationCommandRuntime();

    void configure(AnimationSceneHost* host,
                   const AnimationSceneRecipe& recipe,
                   AnimationCommandLog* log,
                   const AnimationSimulationConfig& simulationConfig,
                   double framesPerSecond,
                   double durationSeconds);
    bool isConfigured() const { return host_ != nullptr; }
    const AnimationCommandRegistry& registry() const { return registry_; }
    AnimationCommandRegistry& registry() { return registry_; }

    // Reset to the Scene Recipe at time 0. Disabled commands become Skipped.
    bool reset(std::string* error = nullptr);
    void restart() { (void)reset(nullptr); }
    void pause() { playing_ = false; }
    void play() { playing_ = true; }
    bool playing() const { return playing_; }

    // Advance forward executing newly crossed commands exactly once.
    bool advanceTo(double timeSeconds, int64_t frameIndex, std::string* error = nullptr);
    // Deterministic seek: time >= current continues, earlier resets/replays.
    bool seekTo(double timeSeconds, int64_t frameIndex, std::string* error = nullptr);
    bool seekFrame(int64_t frameIndex, std::string* error = nullptr);
    bool restartAndPlayTo(double timeSeconds, int64_t frameIndex,
                          std::string* error = nullptr);

    // Validate and (when recording is enabled) record once, then execute now
    // if its timestamp has been reached. Future commands wait for playback.
    bool submit(AnimationCommand command, std::string* error = nullptr);
    // Immediate interactive execution: validates, records once if recording is
    // enabled, executes now and marks Completed (used by UI/brush operations).
    bool submitImmediate(AnimationCommand command, std::string* error = nullptr);
    // Records an operation executed through the CommandManager bridge without
    // executing it a second time (idempotent by command id).
    bool recordExternal(AnimationCommand command, bool alreadyExecuted,
                        std::string* error = nullptr);
    void setRecordingMode(AnimationRecordingMode mode) { recordingMode_ = mode; }
    AnimationRecordingMode recordingMode() const { return recordingMode_; }

    bool undo(std::string* error = nullptr);
    bool redo(std::string* error = nullptr);
    bool canUndo() const { return !executedCommandIds_.empty(); }
    bool canRedo() const { return !redoStack_.empty(); }

    bool validateLog(std::string* error = nullptr,
                     std::vector<std::string>* warnings = nullptr) const;
    bool validateCommandData(AnimationCommand& command, std::string* error = nullptr) const;

    // Fixed-step simulation sampling. Advances/seek deterministically using
    // the configured AnimationSimulationConfig.
    void applySimulationAt(double timeSeconds);
    const AnimationSimulationRuntime& simulation() const { return simulation_; }
    AnimationSimulationRuntime& simulation() { return simulation_; }

    double currentTime() const { return currentTime_; }
    int64_t currentFrame() const { return currentFrame_; }
    double frameDuration() const { return frameDuration_; }
    double duration() const { return duration_; }
    size_t executedCommandCount() const { return executedCommandIds_.size(); }
    const std::vector<std::string>& executedCommandIds() const { return executedCommandIds_; }
    const std::string& lastFailureCommandId() const { return lastFailureCommandId_; }
    const std::string& lastError() const { return lastError_; }
    uint64_t logicalStateHash() const { return host_ ? host_->hostLogicalStateHash() : 0; }

    AnimationLogicalCheckpoint captureCheckpoint() const;
    bool restoreCheckpoint(const AnimationLogicalCheckpoint& checkpoint,
                           std::string* error = nullptr);
    const std::vector<AnimationLogicalCheckpoint>& checkpoints() const { return checkpoints_; }
    void clearCheckpoints() { checkpoints_.clear(); }

private:
    bool rebuildTo(double timeSeconds, int64_t frameIndex, std::string* error);
    bool executeCommand(AnimationCommand& command, bool updateSimulation,
                        std::string* error);
    bool syncSimulationTo(double timeSeconds, std::string* error);
    void resetCommandStatuses();
    void rememberCheckpoint();

    AnimationCommandRegistry registry_;
    AnimationSceneHost* host_ = nullptr;
    AnimationSceneRecipe recipe_;
    AnimationCommandLog* log_ = nullptr;
    AnimationSimulationConfig simulationConfig_;
    AnimationSimulationRuntime simulation_;
    double framesPerSecond_ = 30.0;
    double frameDuration_ = 1.0 / 30.0;
    double duration_ = 0.0;

    double currentTime_ = 0.0;
    int64_t currentFrame_ = 0;
    bool configured_ = false;
    bool playing_ = false;
    AnimationRecordingMode recordingMode_ = AnimationRecordingMode::UserOperations;

    std::vector<std::string> executedCommandIds_;
    std::vector<std::string> redoStack_;
    std::vector<std::string> undoneIds_;
    std::string lastFailureCommandId_;
    std::string activeCommandId_;
    std::string lastError_;
    std::vector<AnimationLogicalCheckpoint> checkpoints_;
};
