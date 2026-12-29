#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/geotime/GeologicalEpochMarker.hpp"
#include "src/world/geotime/GeologicalEvent.hpp"
#include "src/world/geotime/GeologicalHistoryCheckpoint.hpp"
#include "src/world/geotime/GeologicalHistoryDelta.hpp"
#include "src/world/geotime/GeologicalHistoryRegion.hpp"
#include "src/world/geotime/GeologicalSimulationInputs.hpp"
#include "src/world/geotime/GeologicalSimulationProgress.hpp"
#include "src/world/geotime/GeologicalState.hpp"
#include "src/world/geotime/GeologicalTimePoint.hpp"
#include "src/world/geotime/GeologicalTimelineConfig.hpp"

class MemoryBudgetController;

// Deterministic geological history/timeline layer on top of the existing
// GeologicalTimeMachine/GeologicalState implementation (no second geology
// simulator). Provides integer geological time points, named epoch markers,
// historical event editing with invalidation, bounded shared checkpoints,
// checkpoint-assisted random access, transactional cancellation, timeline
// branching with shared immutable prefix checkpoints, compact region history
// caches, deltas, memory-budget integration and serialization/reconstruction.
class GeologicalHistoryTimeline {
public:
    struct BranchInfo {
        std::string id;
        std::string parentId;
        GeologicalTimePoint forkTime;
        std::size_t eventCount = 0;
        std::size_t checkpointCount = 0;
        std::size_t memoryBytes = 0;
        bool root = false;
    };
    struct EvaluationResult {
        bool valid = false;
        bool cancelled = false;
        bool fromCheckpoint = false;
        std::size_t replayedEvents = 0;
        std::size_t totalEvents = 0;
        std::string checkpointName;
        GeologicalTimePoint time;
        double ageMa = 0.0;
        double elapsedMs = 0.0;
        std::shared_ptr<const GeologicalState> state;
        std::string error;
    };

    GeologicalHistoryTimeline();
    ~GeologicalHistoryTimeline();
    GeologicalHistoryTimeline(const GeologicalHistoryTimeline&) = delete;
    GeologicalHistoryTimeline& operator=(const GeologicalHistoryTimeline&) =
        delete;

    // Optional Task 27 memory budget controller (non-owning; must outlive
    // this timeline). Historical checkpoints/states are reconstructible
    // Geology data and are charged once by shared ownership.
    void setMemoryBudgetController(MemoryBudgetController* controller);
    MemoryBudgetController* memoryBudgetController() const {
        return memoryBudgetController_;
    }

    bool initialize(const GeologicalTimelineConfig& config,
                    std::shared_ptr<const HeightFunction> initialTerrain,
                    const BoundingBox& bounds,
                    const GeologicalSimulationInputs& inputs = {},
                    std::string* error = nullptr);
    bool initialized() const;
    const GeologicalTimelineConfig& rootConfig() const;
    const BoundingBox& bounds() const;
    const std::string& lastError() const;
    const std::string& lastBudgetDiagnostic() const;

    // Time model (origin = timeline start, elapsed years forward).
    GeologicalTimePoint duration() const;
    GeologicalTimePoint timeFromAgeMa(double ageMa) const;
    double ageMaFromTime(GeologicalTimePoint time) const;
    GeologicalTimePoint currentTime(
        const std::string& branchId = "main") const;
    std::shared_ptr<const GeologicalState> currentState(
        const std::string& branchId = "main") const;

    // Named epoch markers.
    void addEpochMarker(const GeologicalEpochMarker& marker);
    const std::vector<GeologicalEpochMarker>& epochMarkers() const;
    const GeologicalEpochMarker* findEpochMarker(const std::string& id) const;
    std::string epochNameAt(GeologicalTimePoint time) const;

    // Event history (branch-local; parent immutable).
    std::vector<GeologicalEvent> events(
        const std::string& branchId = "main") const;
    bool setEventEnabled(const std::string& branchId,
                         const std::string& eventId, bool enabled);
    bool setEventIntensity(const std::string& branchId,
                           const std::string& eventId, float intensity);
    bool addEvent(const std::string& branchId, const GeologicalEvent& event,
                  std::string* error = nullptr);
    bool removeEvent(const std::string& branchId,
                     const std::string& eventId);
    const std::vector<GeologicalHistoryDelta>& deltas(
        const std::string& branchId = "main") const;

    // Timeline branching.
    bool createBranch(const std::string& branchId,
                      const std::string& parentBranchId,
                      GeologicalTimePoint forkTime,
                      std::string* error = nullptr);
    bool deleteBranch(const std::string& branchId, std::string* error = nullptr);
    bool hasBranch(const std::string& branchId) const;
    std::vector<BranchInfo> branches() const;
    std::string rootBranchId() const { return "main"; }

    // Checkpoints (shared immutable states; bounded automatic retention).
    bool createCheckpoint(const std::string& branchId, const std::string& name,
                          bool automatic = false,
                          std::string* error = nullptr);
    bool removeCheckpoint(const std::string& branchId,
                          const std::string& name);
    std::vector<std::shared_ptr<const GeologicalHistoryCheckpoint>>
    checkpoints(const std::string& branchId = "main") const;

    // Transactional random-access evaluation. Cancellation/failure leaves the
    // branch's committed current state and checkpoints untouched. Uses the
    // closest resumable checkpoint <= target and replays only later events.
    EvaluationResult evaluateAt(
        const std::string& branchId, GeologicalTimePoint time,
        const std::atomic<bool>* cancel = nullptr,
        const std::function<void(const GeologicalSimulationProgress&)>&
            progress = {});
    EvaluationResult evaluateAtAgeMa(
        const std::string& branchId, double ageMa,
        const std::atomic<bool>* cancel = nullptr,
        const std::function<void(const GeologicalSimulationProgress&)>&
            progress = {});

    // Region history / compact profiles and spatial event filtering.
    std::vector<std::string> eventsAffectingRegion(
        const std::string& branchId, const BoundingBox& region) const;
    std::shared_ptr<const GeologicalRegionProfile> regionProfileAt(
        const std::string& branchId, GeologicalTimePoint time,
        const BoundingBox& region,
        const std::atomic<bool>* cancel = nullptr);
    std::size_t regionHistoryCount() const;

    // Diagnostics and memory accounting.
    std::size_t memoryUsageBytes() const;
    std::size_t checkpointMemoryBytes(
        const std::string& branchId = "main") const;
    std::size_t regionCacheMemoryBytes() const;
    std::size_t historyStorageBytes() const;
    std::size_t evaluationCount() const;
    std::size_t replayEventsTotal() const;
    std::size_t checkpointsUsedTotal() const;
    std::size_t checkpointHits() const { return checkpointsUsedTotal(); }

    // Versioned history serialization (compact event/config/epoch/branch
    // document; states are deterministically reconstructed on restore).
    geojson::Value serializeHistory() const;
    bool restoreHistory(const geojson::Value& document,
                        std::shared_ptr<const HeightFunction> initialTerrain,
                        const BoundingBox& bounds,
                        const GeologicalSimulationInputs& inputs = {},
                        std::string* error = nullptr);

private:
    struct Branch {
        std::string id;
        std::string parentId;
        bool root = false;
        GeologicalTimePoint forkTime;
        GeologicalTimelineConfig config;
        std::shared_ptr<const HeightFunction> initialTerrain;
        BoundingBox bounds;
        GeologicalSimulationInputs inputs;
        std::vector<std::shared_ptr<const GeologicalHistoryCheckpoint>>
            checkpoints;
        std::vector<GeologicalHistoryDelta> deltas;
        GeologicalTimePoint currentTime;
        std::shared_ptr<const GeologicalState> currentState;
        bool evaluated = false;
        bool currentBoundary = false;
        std::size_t currentNextEventIndex = 0u;
        std::uint64_t nextGeneration = 1u;
    };
    struct RegionCacheEntry {
        std::string key;
        GeologicalHistoryRegion region;
    };

    Branch* findBranchLocked(const std::string& branchId);
    const Branch* findBranchLocked(const std::string& branchId) const;
    bool computeBoundaryIndexLocked(const Branch& branch,
                                    GeologicalTimePoint time,
                                    std::size_t& nextEventIndex) const;
    std::shared_ptr<const GeologicalState> trackState(
        std::shared_ptr<GeologicalState> state);
    std::shared_ptr<const GeologicalRegionProfile> trackProfile(
        std::shared_ptr<GeologicalRegionProfile> profile);
    void invalidateFrom(Branch& branch, GeologicalTimePoint fromTime);
    void collectDeltasLocked(Branch& branch, const GeologicalState& state,
                             GeologicalTimePoint asOf);
    std::string regionCacheKey(const std::string& branchId,
                               GeologicalTimePoint time,
                               const BoundingBox& region) const;

    mutable std::recursive_mutex mutex_;
    bool initialized_ = false;
    GeologicalTimelineConfig rootConfig_;
    BoundingBox bounds_;
    std::shared_ptr<const HeightFunction> initialTerrain_;
    std::unordered_map<std::string, std::unique_ptr<Branch>> branches_;
    std::vector<GeologicalEpochMarker> epochMarkers_;
    std::unordered_map<std::string, RegionCacheEntry> regionCache_;
    MemoryBudgetController* memoryBudgetController_ = nullptr;
    std::string lastError_;
    std::string lastBudgetDiagnostic_;
    std::size_t evaluationCount_ = 0;
    std::size_t replayEventsTotal_ = 0;
    std::size_t checkpointsUsedTotal_ = 0;
};
