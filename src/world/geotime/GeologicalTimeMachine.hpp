#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/geotime/GeologicalEvolutionResult.hpp"
#include "src/world/geotime/GeologicalSimulationInputs.hpp"
#include "src/world/geotime/GeologicalSimulationProgress.hpp"
#include "src/world/geotime/GeologicalTimelineConfig.hpp"

class MemoryBudgetController;

// Stateful deterministic geological time machine. It samples the selected
// initial terrain into a coarse/fine simulation grid, applies the configured
// event schedule in dependency/topological order, delegates erosion-style
// events to the existing ErosionField solver, creates compact strata/fold/
// fault/glacial/coastal/volcanic state, and supports forward simulation,
// selected-age evaluation, pause/resume, reset/replay, bounded checkpoints and
// checkpoint restore. All heavy work is CPU-only; no per-frame progression or
// GPU replacement is introduced.
class GeologicalTimeMachine {
public:
    GeologicalTimeMachine();
    ~GeologicalTimeMachine();
    GeologicalTimeMachine(const GeologicalTimeMachine&) = delete;
    GeologicalTimeMachine& operator=(const GeologicalTimeMachine&) = delete;

    // Optional Task 27 memory-budget controller (non-owning). Geological
    // state/checkpoints are reconstructible derived data charged to
    // Geology; admission denial fails cleanly without partial state.
    void setMemoryBudgetController(MemoryBudgetController* controller);
    MemoryBudgetController* memoryBudgetController() const {
        return memoryBudgetController_;
    }
    std::size_t memoryUsageBytes() const;
    const std::string& lastBudgetDiagnostic() const {
        return lastBudgetDiagnostic_;
    }

    bool initialize(const GeologicalTimelineConfig& config,
                    std::shared_ptr<const HeightFunction> initialTerrain,
                    const BoundingBox& bounds,
                    const GeologicalSimulationInputs& inputs = {});
    bool initialized() const { return initialized_; }
    const GeologicalTimelineConfig& config() const { return config_; }
    const GeologicalSimulationInputs& inputs() const { return inputs_; }
    const BoundingBox& bounds() const { return bounds_; }

    const GeologicalState& initialState() const { return initialState_; }
    const GeologicalState& state() const { return currentState_; }
    std::size_t eventCount() const { return order_.size(); }
    std::size_t nextEventIndex() const { return nextEventIndex_; }
    bool complete() const {
        return initialized_ && nextEventIndex_ >= order_.size() && !partial_;
    }
    bool paused() const { return paused_; }
    bool cancelled() const { return cancelled_; }
    const std::string& lastError() const { return lastError_; }

    // Runs remaining events from the current state. Stops between events when
    // paused or cancelled. Returns true only when the full timeline completes.
    bool simulate(
        const std::atomic<bool>* cancel = nullptr,
        const std::function<void(const GeologicalSimulationProgress&)>&
            progress = {});
    // Processes exactly one next event; useful for pause/resume stepping.
    bool stepEvent();
    // Deterministic evaluation from the initial state to a selected geological
    // age or elapsed time. Does not require every intermediate state to exist.
    bool simulateToAgeMa(
        double ageMa, const std::atomic<bool>* cancel = nullptr,
        const std::function<void(const GeologicalSimulationProgress&)>&
            progress = {});
    bool simulateToElapsedYears(
        double elapsedYears, const std::atomic<bool>* cancel = nullptr,
        const std::function<void(const GeologicalSimulationProgress&)>&
            progress = {});
    // Checkpoint-assisted deterministic evaluation: starts from `baseState`
    // with events before `startEventIndex` already applied and evaluates to
    // `elapsedYears` (applying only subsequent events; cancellation leaves the
    // caller's baseState untouched). Used by GeologicalHistoryTimeline.
    bool simulateFromStateToElapsedYears(
        const GeologicalState& baseState, std::size_t startEventIndex,
        double elapsedYears, const std::atomic<bool>* cancel = nullptr,
        const std::function<void(const GeologicalSimulationProgress&)>&
            progress = {});

    bool reset();
    bool replay(
        const std::atomic<bool>* cancel = nullptr,
        const std::function<void(const GeologicalSimulationProgress&)>&
            progress = {});
    void pause() { paused_ = true; }
    void resume() { paused_ = false; }

    bool createCheckpoint(const std::string& name = "manual");
    bool restoreCheckpoint(const std::string& name);
    bool removeCheckpoint(const std::string& name);
    const std::vector<GeologicalCheckpoint>& checkpoints() const {
        return checkpoints_;
    }

    bool setEventEnabled(const std::string& id, bool enabled);
    bool setEventIntensity(const std::string& id, float intensity);

    GeologicalEvolutionResult result() const;
    std::vector<GeologicalEvent> scheduledEvents() const;

private:
    bool buildSchedule(std::string& error);
    bool applyEvent(GeologicalState& state, const GeologicalEvent& event,
                    double progress, const GeologicalTimelineConfig& config);
    void addAutomaticCheckpoint();
    void publishProgress(
        const std::function<void(const GeologicalSimulationProgress&)>& cb,
        const GeologicalEvent* event, std::size_t completed,
        double elapsed, double ageMa, bool running, bool paused,
        bool cancelled, bool failed, float progress,
        const std::string& message);
    void updateStateTime(GeologicalState& state, double elapsedYears) const;
    void releaseAccounting();
    void updateCurrentAccounting();
    bool admitStateBytes(std::uint64_t bytes, bool deferrable,
                         std::string* diagnostic = nullptr);
    bool trackCheckpointBytes(const std::string& name, std::uint64_t bytes,
                              bool deferrable, std::string* diagnostic = nullptr);
    void releaseCheckpointBytes(const std::string& name);

    bool initialized_ = false;
    bool paused_ = false;
    bool cancelled_ = false;
    bool partial_ = false;
    GeologicalTimelineConfig config_;
    GeologicalSimulationInputs inputs_;
    std::shared_ptr<const HeightFunction> initialTerrain_;
    BoundingBox bounds_;
    GeologicalState initialState_;
    GeologicalState currentState_;
    std::vector<std::size_t> order_;
    std::size_t nextEventIndex_ = 0u;
    std::vector<GeologicalCheckpoint> checkpoints_;
    std::string lastError_;
    double lastSimulationMs_ = 0.0;
    MemoryBudgetController* memoryBudgetController_ = nullptr;
    std::uint64_t accountedInitialBytes_ = 0;
    std::uint64_t accountedCurrentBytes_ = 0;
    std::unordered_map<std::string, std::uint64_t> accountedCheckpointBytes_;
    std::string lastBudgetDiagnostic_;
};
