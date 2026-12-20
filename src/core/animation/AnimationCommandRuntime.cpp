#include "src/core/animation/AnimationCommandRuntime.hpp"

#include <algorithm>
#include <cmath>
#include <set>

#include "src/core/animation/AnimationJson.hpp"
#include "src/core/io/JsonWriter.hpp"

namespace {
constexpr double kTimeEps = 1.0e-9;
bool isWeatherOverrideCommand(const std::string& type) {
    return type == "SetWeatherPreset" || type == "SetWeatherEnabled" ||
           type == "SetTimeOfDay" || type == "SetSeason" ||
           type == "ConfigureWeather";
}
} // namespace

AnimationCommandRuntime::AnimationCommandRuntime() {
    registry_.registerBuiltins();
}

void AnimationCommandRuntime::configure(AnimationSceneHost* host,
                                        const AnimationSceneRecipe& recipe,
                                        AnimationCommandLog* log,
                                        const AnimationSimulationConfig& simulationConfig,
                                        double framesPerSecond,
                                        double durationSeconds) {
    host_ = host;
    recipe_ = recipe;
    log_ = log;
    simulationConfig_ = simulationConfig;
    framesPerSecond_ = framesPerSecond > 0.0 ? framesPerSecond : 30.0;
    frameDuration_ = 1.0 / framesPerSecond_;
    duration_ = std::max(0.0, durationSeconds);
    simulation_.configure(simulationConfig_, frameDuration_, recipe_.seed);
}

void AnimationCommandRuntime::resetCommandStatuses() {
    if (!log_) return;
    for (AnimationCommand& c : log_->commands) {
        c.error.clear();
        c.validationInfo.clear();
        if (!c.enabled) c.status = AnimationCommandStatus::Skipped;
        else if (std::find(undoneIds_.begin(), undoneIds_.end(), c.id) != undoneIds_.end())
            c.status = AnimationCommandStatus::Cancelled;
        else c.status = AnimationCommandStatus::Pending;
    }
}

bool AnimationCommandRuntime::reset(std::string* error) {
    if (!host_ || !log_) {
        if (error) *error = "command runtime is not configured";
        return false;
    }
    return rebuildTo(0.0, 0, error);
}

bool AnimationCommandRuntime::rebuildTo(double timeSeconds, int64_t frameIndex,
                                        std::string* error) {
    if (!host_ || !log_) {
        if (error) *error = "command runtime is not configured";
        return false;
    }
    std::string resetError;
    if (!host_->hostReset(recipe_, &resetError)) {
        lastError_ = "scene recipe reset failed: " + resetError;
        if (error) *error = lastError_;
        return false;
    }
    simulation_.configure(simulationConfig_, frameDuration_, recipe_.seed);
    resetCommandStatuses();
    syncSimulationTo(0.0, nullptr);
    executedCommandIds_.clear();
    lastFailureCommandId_.clear();
    lastError_.clear();
    currentTime_ = 0.0;
    currentFrame_ = 0;
    configured_ = true;

    // Replay enabled commands up to the target using deterministic readiness.
    std::vector<const AnimationCommand*> order;
    std::string orderError;
    if (!log_->executionOrder(order, &orderError, true)) {
        lastError_ = orderError;
        if (error) *error = lastError_;
        return false;
    }
    std::set<std::string> completed;
    std::set<std::string> blockedFailed;
    const double target = std::max(0.0, timeSeconds);
    for (;;) {
        const AnimationCommand* next = nullptr;
        for (const AnimationCommand* c : order) {
            if (completed.count(c->id)) continue;
            if (blockedFailed.count(c->id)) continue;
            if (std::find(undoneIds_.begin(), undoneIds_.end(), c->id) != undoneIds_.end()) continue;
            if (c->timeSeconds > target + kTimeEps) continue;
            // Dependency readiness: allow dependencies that completed; if a
            // dependency is disabled or undone, fail this command when ready.
            bool depsReady = true;
            bool depFailed = false;
            for (const std::string& dep : c->dependencies) {
                if (completed.count(dep)) continue;
                const AnimationCommand* d = log_->find(dep);
                if (d && d->status == AnimationCommandStatus::Failed) {
                    depFailed = true;
                    break;
                }
                if (!d || !d->enabled ||
                    std::find(undoneIds_.begin(), undoneIds_.end(), dep) != undoneIds_.end()) {
                    depFailed = true;
                    break;
                }
                depsReady = false;
                break;
            }
            if (depFailed) {
                AnimationCommand* mutableCmd = log_->find(c->id);
                if (mutableCmd) {
                    mutableCmd->status = AnimationCommandStatus::Failed;
                    mutableCmd->error = "dependency not completed";
                }
                lastFailureCommandId_ = c->id;
                lastError_ = "command '" + c->id + "' dependency not completed";
                blockedFailed.insert(c->id);
                if (error) *error = lastError_;
                return false;
            }
            if (!depsReady) continue;
            next = c;
            break;
        }
        if (!next) break;
        AnimationCommand* mutableCmd = log_->find(next->id);
        if (!mutableCmd) continue;
        std::string execError;
        if (!executeCommand(*mutableCmd, true, &execError)) {
            if (error) *error = lastError_;
            return false;
        }
        completed.insert(mutableCmd->id);
        executedCommandIds_.push_back(mutableCmd->id);
    }
    currentTime_ = target;
    currentFrame_ = std::max<int64_t>(0, frameIndex);
    if (!syncSimulationTo(target, error)) return false;
    return true;
}

bool AnimationCommandRuntime::syncSimulationTo(double timeSeconds, std::string* error) {
    if (!host_) return false;
    if (timeSeconds + kTimeEps < simulation_.simulationTime())
        simulation_.seekTo(timeSeconds);
    else
        simulation_.advanceTo(timeSeconds);
    geojson::Value stateJson;
    {
        JsonWriter w;
        simulation_.state().writeJson(w);
        stateJson = animationJsonParseOrNull(w.str());
    }
    if (!host_->hostApplySimulation(stateJson, simulationConfig_, error)) {
        if (error) lastError_ = "simulation apply failed: " + *error;
        return false;
    }
    return true;
}

bool AnimationCommandRuntime::validateCommandData(AnimationCommand& command,
                                                  std::string* error) const {
    if (!registry_.migrateCommand(command, error)) return false;
    if (!registry_.validateCommand(command, error)) return false;
    command.sortDependencies();
    if (!command.id.empty() && std::find(command.dependencies.begin(),
                                         command.dependencies.end(),
                                         command.id) != command.dependencies.end()) {
        if (error) *error = "command depends on itself: " + command.id;
        return false;
    }
    return true;
}

bool AnimationCommandRuntime::executeCommand(AnimationCommand& command,
                                             bool updateSimulation,
                                             std::string* error) {
    if (!host_) {
        if (error) *error = "no scene host";
        return false;
    }
    lastFailureCommandId_.clear();
    std::string validationError;
    if (!validateCommandData(command, &validationError)) {
        command.status = AnimationCommandStatus::Failed;
        command.error = validationError;
        lastFailureCommandId_ = command.id;
        lastError_ = "command '" + command.id + "' validation failed: " + validationError;
        if (error) *error = lastError_;
        return false;
    }
    command.status = AnimationCommandStatus::Validated;
    command.validationInfo = "validated";
    command.status = AnimationCommandStatus::Executing;
    if (updateSimulation)
        updateSimulation = !simulation_.config().deterministic ? false : updateSimulation;
    if (updateSimulation) {
        std::string simError;
        if (!syncSimulationTo(command.timeSeconds, &simError)) {
            command.status = AnimationCommandStatus::Failed;
            command.error = simError;
            lastFailureCommandId_ = command.id;
            return false;
        }
    }
    std::string execError;
    activeCommandId_ = command.id;
    if (!registry_.executeCommand(command, *host_, &execError)) {
        activeCommandId_.clear();
        command.status = AnimationCommandStatus::Failed;
        command.error = execError.empty() ? "execution failed" : execError;
        lastFailureCommandId_ = command.id;
        lastError_ = "command '" + command.id + "' (" + command.type +
            ", time " + std::to_string(command.timeSeconds) +
            "s, frame " + std::to_string(command.frameIndex) + ") failed: " + command.error;
        if (error) *error = lastError_;
        return false;
    }
    activeCommandId_.clear();
    command.status = AnimationCommandStatus::Completed;
    command.error.clear();
    command.validationInfo = "validated";

    // Discrete weather commands update the deterministic simulation state as
    // well so subsequent fixed steps transition from the new selection.
    if (isWeatherOverrideCommand(command.type)) {
        if (command.type == "SetWeatherPreset") {
            const geojson::Value* v = animationJsonMember(command.parameters, "preset");
            if (!v) v = animationJsonMember(command.parameters, "value");
            if (v && v->type == geojson::Value::Type::String)
                simulation_.setWeatherPreset(v->string);
            else if (v && animationJsonIsFiniteNumber(*v)) {
                static const char* names[] = {"Clear", "PartlyCloudy", "Overcast", "Rain", "Storm", "Fog", "Snow"};
                simulation_.setWeatherPreset(names[std::clamp(static_cast<int>(std::llround(v->number)), 0, 6)]);
            }
        } else if (command.type == "SetWeatherEnabled") {
            const geojson::Value* v = animationJsonMember(command.parameters, "enabled");
            if (!v) v = animationJsonMember(command.parameters, "value");
            if (v && v->type == geojson::Value::Type::Bool)
                simulation_.applyWeatherOverride(v->boolean);
        } else if (command.type == "SetTimeOfDay") {
            const geojson::Value* v = animationJsonMember(command.parameters, "timeOfDay");
            if (!v) v = animationJsonMember(command.parameters, "value");
            if (v && v->type == geojson::Value::Type::String)
                simulation_.setTimeOfDay(v->string);
        } else if (command.type == "SetSeason") {
            const geojson::Value* v = animationJsonMember(command.parameters, "season");
            if (!v) v = animationJsonMember(command.parameters, "value");
            if (v && v->type == geojson::Value::Type::String)
                simulation_.setSeason(v->string);
        }
        std::string simError;
        geojson::Value stateJson;
        {
            JsonWriter w;
            simulation_.state().writeJson(w);
            stateJson = animationJsonParseOrNull(w.str());
        }
        if (!host_->hostApplySimulation(stateJson, simulationConfig_, &simError)) {
            command.status = AnimationCommandStatus::Failed;
            command.error = "simulation state apply failed: " + simError;
            lastFailureCommandId_ = command.id;
            lastError_ = command.error;
            if (error) *error = lastError_;
            return false;
        }
    }
    return true;
}

bool AnimationCommandRuntime::advanceTo(double timeSeconds, int64_t frameIndex,
                                        std::string* error) {
    if (!host_ || !log_) {
        if (error) *error = "command runtime is not configured";
        return false;
    }
    const double target = std::max(0.0, timeSeconds);
    if (!configured_ || target + kTimeEps < currentTime_) {
        return rebuildTo(target, frameIndex, error);
    }
    if (target <= currentTime_ + kTimeEps && frameIndex >= currentFrame_) {
        currentFrame_ = std::max<int64_t>(0, frameIndex);
        if (!syncSimulationTo(target, error)) return false;
        return true;
    }
    std::vector<const AnimationCommand*> order;
    std::string orderError;
    if (!log_->executionOrder(order, &orderError, true)) {
        lastError_ = orderError;
        if (error) *error = lastError_;
        return false;
    }
    std::set<std::string> completed(executedCommandIds_.begin(), executedCommandIds_.end());
    std::set<std::string> failed;
    for (;;) {
        const AnimationCommand* next = nullptr;
        for (const AnimationCommand* c : order) {
            if (completed.count(c->id) || failed.count(c->id)) continue;
            if (std::find(undoneIds_.begin(), undoneIds_.end(), c->id) != undoneIds_.end()) continue;
            if (c->timeSeconds > target + kTimeEps) continue;
            bool ready = true;
            bool depBad = false;
            for (const std::string& dep : c->dependencies) {
                if (completed.count(dep)) continue;
                const AnimationCommand* d = log_->find(dep);
                if (!d || !d->enabled ||
                    std::find(undoneIds_.begin(), undoneIds_.end(), dep) != undoneIds_.end() ||
                    d->status == AnimationCommandStatus::Failed) {
                    depBad = true;
                    break;
                }
                ready = false;
                break;
            }
            if (depBad) {
                if (AnimationCommand* mutableCmd = log_->find(c->id)) {
                    mutableCmd->status = AnimationCommandStatus::Failed;
                    mutableCmd->error = "dependency not completed";
                    lastFailureCommandId_ = c->id;
                    lastError_ = "command '" + c->id + "' dependency not completed";
                    if (error) *error = lastError_;
                    return false;
                }
                failed.insert(c->id);
                continue;
            }
            if (!ready) continue;
            next = c;
            break;
        }
        if (!next) break;
        AnimationCommand* mutableCmd = log_->find(next->id);
        if (!mutableCmd) continue;
        std::string execError;
        if (!executeCommand(*mutableCmd, true, &execError)) {
            if (error) *error = lastError_;
            return false;
        }
        completed.insert(mutableCmd->id);
        executedCommandIds_.push_back(mutableCmd->id);
    }
    currentTime_ = target;
    currentFrame_ = std::max<int64_t>(0, frameIndex);
    if (!syncSimulationTo(target, error)) return false;
    if (simulationConfig_.checkpointsEnabled) rememberCheckpoint();
    return true;
}

bool AnimationCommandRuntime::seekTo(double timeSeconds, int64_t frameIndex,
                                     std::string* error) {
    const double target = std::max(0.0, timeSeconds);
    if (!configured_ || target + kTimeEps < currentTime_)
        return rebuildTo(target, frameIndex, error);
    return advanceTo(target, frameIndex, error);
}

bool AnimationCommandRuntime::seekFrame(int64_t frameIndex, std::string* error) {
    const int64_t clamped = std::max<int64_t>(0, frameIndex);
    const double t = static_cast<double>(clamped) / framesPerSecond_;
    return seekTo(t, clamped, error);
}

bool AnimationCommandRuntime::restartAndPlayTo(double timeSeconds, int64_t frameIndex,
                                               std::string* error) {
    if (!rebuildTo(0.0, 0, error)) return false;
    return advanceTo(timeSeconds, frameIndex, error);
}

bool AnimationCommandRuntime::submit(AnimationCommand command, std::string* error) {
    if (!host_ || !log_) {
        if (error) *error = "command runtime is not configured";
        return false;
    }
    if (!validateCommandData(command, error)) return false;
    const bool recording = recordingMode_ != AnimationRecordingMode::Disabled;
    command.recorded = recording;
    if (recording) {
        const bool exists = !command.id.empty() && log_->contains(command.id);
        if (exists) {
            // Idempotent boundary: an already-recorded command is never
            // duplicated through CommandManager/EventManager.
            AnimationCommand* existing = log_->find(command.id);
            if (!existing) return false;
            if (existing->status == AnimationCommandStatus::Completed ||
                existing->status == AnimationCommandStatus::Executing) {
                return true;
            }
            command.sequence = existing->sequence;
            if (!log_->edit(command.id, command, error)) return false;
        } else {
            if (command.id.empty()) command.id = log_->allocateId();
            if (command.sequence == 0) command.sequence = log_->allocateSequence();
            if (!log_->add(command, error)) return false;
        }
    }
    if (command.timeSeconds <= currentTime_ + kTimeEps) {
        AnimationCommand* stored = recording ? log_->find(command.id) : nullptr;
        AnimationCommand local = command;
        AnimationCommand& target = stored ? *stored : local;
        if (!executeCommand(target, true, error)) return false;
        if (recording && stored) executedCommandIds_.push_back(stored->id);
        if (recording) redoStack_.clear();
        undoneIds_.erase(std::remove(undoneIds_.begin(), undoneIds_.end(), target.id),
                         undoneIds_.end());
    }
    return true;
}

bool AnimationCommandRuntime::submitImmediate(AnimationCommand command,
                                               std::string* error) {
    if (!host_ || !log_) {
        if (error) *error = "command runtime is not configured";
        return false;
    }
    if (!validateCommandData(command, error)) return false;
    const bool recording = recordingMode_ != AnimationRecordingMode::Disabled;
    command.recorded = recording;
    if (recording) {
        if (!command.id.empty() && log_->contains(command.id)) {
            AnimationCommand* existing = log_->find(command.id);
            if (existing && existing->status == AnimationCommandStatus::Completed)
                return true;
            if (existing) command.sequence = existing->sequence;
        } else {
            if (command.id.empty()) command.id = log_->allocateId();
            if (command.sequence == 0) command.sequence = log_->allocateSequence();
            if (!log_->add(command, error)) return false;
        }
    }
    AnimationCommand* stored = recording ? log_->find(command.id) : nullptr;
    AnimationCommand local = command;
    AnimationCommand& target = stored ? *stored : local;
    if (!executeCommand(target, false, error)) return false;
    currentTime_ = std::max(currentTime_, command.timeSeconds);
    if (command.frameIndex >= 0) currentFrame_ = std::max(currentFrame_, command.frameIndex);
    if (recording && stored && std::find(executedCommandIds_.begin(), executedCommandIds_.end(), stored->id) == executedCommandIds_.end())
        executedCommandIds_.push_back(stored->id);
    redoStack_.clear();
    undoneIds_.erase(std::remove(undoneIds_.begin(), undoneIds_.end(), target.id), undoneIds_.end());
    return true;
}

bool AnimationCommandRuntime::recordExternal(AnimationCommand command,
                                             bool alreadyExecuted,
                                             std::string* error) {
    if (!log_) {
        // Recording can still be disabled; caller executed the operation via
        // the regular command path.
        if (!command.recorded || recordingMode_ == AnimationRecordingMode::Disabled) return true;
        if (error) *error = "command log unavailable for recording";
        return false;
    }
    if (recordingMode_ == AnimationRecordingMode::Disabled) return true;
    if (!validateCommandData(command, error)) return false;
    command.recorded = true;
    if (!command.id.empty() && log_->contains(command.id)) return true; // once only
    if (command.id.empty()) command.id = log_->allocateId();
    if (command.sequence == 0) command.sequence = log_->allocateSequence();
    if (alreadyExecuted) {
        command.status = AnimationCommandStatus::Completed;
        command.validationInfo = "validated";
    } else {
        command.status = AnimationCommandStatus::Pending;
    }
    return log_->add(command, error);
}

bool AnimationCommandRuntime::undo(std::string* error) {
    if (!configured_ || executedCommandIds_.empty()) {
        if (error) *error = "nothing to undo";
        return false;
    }
    const std::string id = executedCommandIds_.back();
    executedCommandIds_.pop_back();
    undoneIds_.push_back(id);
    if (AnimationCommand* c = log_ ? log_->find(id) : nullptr) {
        c->status = AnimationCommandStatus::Cancelled;
        c->validationInfo = "undone";
    }
    redoStack_.push_back(id);
    const double t = currentTime_;
    const int64_t f = currentFrame_;
    if (!rebuildTo(t, f, error)) return false;
    if (AnimationCommand* c = log_ ? log_->find(id) : nullptr)
        c->status = AnimationCommandStatus::Cancelled;
    return true;
}

bool AnimationCommandRuntime::redo(std::string* error) {
    if (!configured_ || redoStack_.empty()) {
        if (error) *error = "nothing to redo";
        return false;
    }
    const std::string id = redoStack_.back();
    redoStack_.pop_back();
    undoneIds_.erase(std::remove(undoneIds_.begin(), undoneIds_.end(), id), undoneIds_.end());
    const double t = currentTime_;
    const int64_t f = currentFrame_;
    if (!rebuildTo(t, f, error)) return false;
    const AnimationCommand* c = log_ ? log_->find(id) : nullptr;
    if (!c || c->status != AnimationCommandStatus::Completed) {
        // Restore undone state if the command was outside the current time.
        undoneIds_.push_back(id);
        redoStack_.push_back(id);
        if (error) *error = "redo command could not be replayed at current time";
        return false;
    }
    return true;
}

bool AnimationCommandRuntime::validateLog(std::string* error,
                                          std::vector<std::string>* warnings) const {
    if (!log_) {
        if (error) *error = "command log is unavailable";
        return false;
    }
    return log_->validate(registry_, framesPerSecond_, duration_, error, warnings);
}

void AnimationCommandRuntime::applySimulationAt(double timeSeconds) {
    if (!host_) return;
    syncSimulationTo(std::max(0.0, timeSeconds), nullptr);
}

AnimationLogicalCheckpoint AnimationCommandRuntime::captureCheckpoint() const {
    AnimationLogicalCheckpoint cp;
    cp.timeSeconds = currentTime_;
    cp.frameIndex = currentFrame_;
    cp.executedCommandCount = executedCommandIds_.size();
    cp.executedCommandIds = executedCommandIds_;
    cp.commandLogHash = log_ ? log_->contentHash() : 0;
    if (log_ && !log_->commands.empty()) {
        uint64_t maxSeq = 0;
        for (const AnimationCommand& c : log_->commands) maxSeq = std::max(maxSeq, c.sequence);
        cp.lastCommandSequence = maxSeq;
    }
    cp.fixedTimeStep = simulation_.fixedTimeStep();
    cp.simulationStepCount = simulation_.stepCount();
    cp.simulationTime = simulation_.simulationTime();
    cp.simulationStateHash = simulation_.state().contentHash();
    cp.propertyEvaluationTime = currentTime_;
    cp.hostLogicalStateHash = host_ ? host_->hostLogicalStateHash() : 0;
    cp.proceduralState.type = geojson::Value::Type::Object;
    auto setStr = [&](const char* key, const std::string& value) {
        geojson::Value v;
        v.type = geojson::Value::Type::String;
        v.string = value;
        animationJsonSetMember(cp.proceduralState, key, std::move(v));
    };
    setStr("recipeSceneType", recipe_.sceneType);
    setStr("recipeSeed", std::to_string(recipe_.seed));
    setStr("simulationSeed", std::to_string(simulation_.seed()));
    cp.proceduralStateHash = animationJsonHash(cp.proceduralState);
    return cp;
}

bool AnimationCommandRuntime::restoreCheckpoint(const AnimationLogicalCheckpoint& checkpoint,
                                                std::string* error) {
    if (checkpoint.containsForbiddenState()) {
        if (error) *error = "checkpoint contains forbidden generated scene state";
        return false;
    }
    if (!rebuildTo(checkpoint.timeSeconds, checkpoint.frameIndex, error)) return false;
    if (checkpoint.simulationStepCount != simulation_.stepCount()) {
        if (error) *error = "checkpoint simulation step mismatch after deterministic replay";
        return false;
    }
    if (checkpoint.simulationStateHash != 0 &&
        checkpoint.simulationStateHash != simulation_.state().contentHash()) {
        if (error) *error = "checkpoint simulation state hash mismatch";
        return false;
    }
    if (checkpoint.hostLogicalStateHash != 0 && host_ &&
        checkpoint.hostLogicalStateHash != host_->hostLogicalStateHash()) {
        if (error) *error = "checkpoint logical state hash mismatch";
        return false;
    }
    return true;
}

void AnimationCommandRuntime::rememberCheckpoint() {
    if (!simulationConfig_.checkpointsEnabled) return;
    if (!checkpoints_.empty() &&
        std::fabs(checkpoints_.back().timeSeconds - currentTime_) < kTimeEps &&
        checkpoints_.back().executedCommandIds == executedCommandIds_) return;
    checkpoints_.push_back(captureCheckpoint());
    if (checkpoints_.size() > 64) checkpoints_.erase(checkpoints_.begin());
}
