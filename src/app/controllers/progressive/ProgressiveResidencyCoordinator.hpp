#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "src/app/controllers/progressive/ProgressiveResidencyCoordinatorConfig.hpp"
#include "src/app/controllers/progressive/ProgressiveResidencyMapping.hpp"
#include "src/app/controllers/progressive/ProgressiveResidencyPumpResult.hpp"
#include "src/app/controllers/progressive/ProgressiveResidencyWorkDiagnostic.hpp"
#include "src/app/controllers/progressive/ProgressiveResidencyWorkPhase.hpp"
#include "src/app/controllers/progressive/ProgressiveResidencyWorkRequest.hpp"
#include "src/app/controllers/progressive/ProgressiveSourceIdentityComponents.hpp"
#include "src/app/controllers/progressive/ProgressiveSourceIdentityResult.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveRepresentationController.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveSourceIdentity.hpp"
#include "src/geometry/octree/residency/ChunkLifecycleEvent.hpp"
#include "src/geometry/octree/residency/ChunkLifecycleListener.hpp"
#include "src/geometry/octree/residency/ChunkResidencyManager.hpp"
#include "src/geometry/octree/traversal/CameraPrioritySnapshot.hpp"
#include "src/geometry/octree/traversal/FrameBudget.hpp"
#include "src/geometry/octree/traversal/FrameScheduleResult.hpp"
#include "src/geometry/octree/traversal/HierarchicalWorkScheduler.hpp"
#include "src/geometry/octree/traversal/WorkCandidateInput.hpp"

// CPU-only Task E coordinator bridge between Task C HierarchicalWorkScheduler,
// Task D ProgressiveRepresentationController and the existing Phase 5B
// ChunkResidencyManager. The coordinator owns one actual scheduler and one
// actual progressive controller and does not implement a second scheduler,
// residency manager, pager or representation state machine. Task D core has no
// dependency on this class or on residency headers.
class ProgressiveResidencyCoordinator final : public ChunkLifecycleListener {
public:
    using ContentEpochProvider = std::function<std::uint64_t()>;

    ProgressiveResidencyCoordinator(
        ChunkResidencyManager& manager, std::uint64_t sceneBindingToken,
        ContentEpochProvider contentEpochProvider = {},
        ProgressiveResidencyCoordinatorConfig config = {});
    ~ProgressiveResidencyCoordinator() override;

    ProgressiveResidencyCoordinator(const ProgressiveResidencyCoordinator&) = delete;
    ProgressiveResidencyCoordinator& operator=(
        const ProgressiveResidencyCoordinator&) = delete;

    ProgressiveStatus bind();
    void unbind();
    bool bound() const { return bound_.load(std::memory_order_acquire); }

    // Bounded deterministic main-thread pump. Events and manager completion
    // polling are processed first, then source identity/epoch refresh,
    // re-registration, active selected work retry, optional Task C beginFrame,
    // residency mapping/page-in demand, protected capture and Task D
    // stage/eligibility/commit. No blocking IO or tree/manager lock is held
    // across async work.
    ProgressiveResidencyPumpResult pump(
        const CameraPrioritySnapshot* snapshot = nullptr,
        const FrameBudget* budget = nullptr);

    SchedulerStatus registerWork(const WorkCandidateInput& candidate,
                                 const ProgressiveResidencyWorkRequest& request,
                                 std::uint64_t expectedSchedulerGeneration = 0);
    SchedulerStatus completeWork(const WorkIdentity& identity,
                                 std::uint64_t expectedSchedulerGeneration = 0);
    SchedulerStatus cancelWork(const WorkIdentity& identity,
                               std::uint64_t expectedSchedulerGeneration = 0);
    SchedulerStatus resumeWork(const WorkIdentity& identity,
                               std::uint64_t expectedSchedulerGeneration = 0);

    const ProgressiveSourceIdentity& activeSourceIdentity() const {
        return activeIdentity_;
    }
    const ProgressiveSourceIdentityComponents& activeSourceComponents() const {
        return activeComponents_;
    }
    HierarchicalWorkScheduler& scheduler() { return scheduler_; }
    const HierarchicalWorkScheduler& scheduler() const { return scheduler_; }
    ProgressiveRepresentationController& progressiveController() {
        return progressive_;
    }
    const ProgressiveRepresentationController& progressiveController() const {
        return progressive_;
    }
    const ProgressiveResidencyCoordinatorConfig& config() const {
        return config_;
    }
    std::optional<ProgressiveResidencyWorkDiagnostic> workDiagnostic(
        const WorkIdentity& identity) const;
    std::size_t bindingCount() const { return bindings_.size(); }
    std::size_t ownedTicketCount() const { return ownedTickets_.size(); }
    std::size_t activeSelectedCount() const { return activeSelected_.size(); }
    const std::string& lastDiagnostic() const { return lastDiagnostic_; }

    // ChunkLifecycleListener: thread-safe bounded enqueue only; no manager,
    // scheduler, controller or scene mutation occurs on callback threads.
    void onChunkLifecycleEvent(const ChunkLifecycleEvent& event) override;

private:
    struct Binding {
        ProgressiveResidencyWorkRequest request;
        WorkCandidateInput candidate;
        bool registered = false;
        bool cancelled = false;
        bool terminal = false;
        bool representationDone = false;
        std::uint32_t retryCount = 0u;
        ProgressiveResidencyWorkDiagnostic diagnostic;
    };
    struct OwnedTicket {
        std::uint64_t ticket = 0u;
        ChunkKey key;
    };
    struct RelevantState {
        ChunkKey key;
        bool present = false;
        std::uint64_t treeGeneration = 0u;
        std::uint64_t currentRevision = 0u;
        std::uint64_t recordGeneration = 0u;
        ChunkResidencyState residency = ChunkResidencyState::PagedOut;
        bool pendingDetach = false;
        std::uint64_t pendingPageOutRequestId = 0u;
        bool loadInFlight = false;
        bool pendingAttach = false;
        bool operator==(const RelevantState&) const = default;
    };

    struct ProtectedCaptureScratch {
        ProgressiveNodeSet base;
        ProgressiveChildGroup group;
        std::vector<ProgressiveNode> childNodes;
    };

    bool relevantKey(const ChunkKey& key) const;
    std::vector<RelevantState> collectRelevantState() const;
    ProgressiveSourceIdentityResult buildIdentity(
        const std::vector<RelevantState>& states,
        std::uint64_t contentEpoch) const;
    bool ensureOrRefreshSource(ProgressiveResidencyPumpResult& result,
                               bool forceInvalidation);
    void invalidateSource(const std::vector<RelevantState>& newState,
                          std::uint64_t contentEpoch,
                          ProgressiveResidencyPumpResult& result);
    void autoReRegisterBindings(ProgressiveResidencyPumpResult& result);
    bool processEvents(ProgressiveResidencyPumpResult& result,
                       bool& needResync);
    void processActiveSelected(ProgressiveResidencyPumpResult& result);
    void processWorkIdentity(const WorkIdentity& identity, bool selected,
                             ProgressiveResidencyPumpResult& result);
    void finalizeSelectedIfDone(const WorkIdentity& identity,
                                ProgressiveResidencyPumpResult& result);
    ProgressiveStatus attemptCapture(Binding& binding,
                                     ProgressiveResidencyPumpResult& result);
    ProgressiveStatus ensurePageInDemand(
        Binding& binding, const ProgressiveResidencyMapping& mapping,
        bool& issued, ProgressiveResidencyPumpResult& result);
    void releaseUnusedOwnedTicketFor(const ChunkKey& key,
                                     ProgressiveResidencyPumpResult* result);
    void cancelOwnedTicket(const ChunkKey& key, bool countCancellation,
                           ProgressiveResidencyPumpResult* result);
    void removeBindingIfCancelled(const WorkIdentity& identity);

    ChunkResidencyManager& manager_;
    std::uint64_t sceneBindingToken_ = 0u;
    ContentEpochProvider contentEpochProvider_;
    ProgressiveResidencyCoordinatorConfig config_;
    HierarchicalWorkScheduler scheduler_;
    ProgressiveRepresentationController progressive_;

    std::atomic<bool> bound_{false};
    std::atomic<bool> acceptingEvents_{false};
    mutable std::mutex eventMutex_;
    std::deque<ChunkLifecycleEvent> eventQueue_;
    bool eventOverflow_ = false;
    std::size_t droppedEvents_ = 0u;

    std::map<WorkIdentity, Binding> bindings_;
    std::set<ChunkKey> allKeys_;
    std::set<WorkIdentity> activeSelected_;
    std::map<ChunkKey, OwnedTicket> ownedTickets_;
    std::vector<RelevantState> activeSourceState_;
    bool sourceInitialized_ = false;
    std::uint64_t sourceSnapshotId_ = 0u;
    ProgressiveSourceIdentity activeIdentity_;
    ProgressiveSourceIdentityComponents activeComponents_;
    std::uint64_t lastContentEpoch_ = 0u;
    std::string lastDiagnostic_;
};
