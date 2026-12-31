#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "src/geometry/octree/traversal/CameraPrioritySnapshot.hpp"
#include "src/geometry/octree/traversal/FrameBudget.hpp"
#include "src/geometry/octree/traversal/FrameScheduleResult.hpp"
#include "src/geometry/octree/traversal/SchedulerConfig.hpp"
#include "src/geometry/octree/traversal/SchedulerStatus.hpp"
#include "src/geometry/octree/traversal/WorkCandidateInput.hpp"
#include "src/geometry/octree/traversal/WorkIdentity.hpp"
#include "src/geometry/octree/traversal/WorkItem.hpp"

struct HierarchicalWorkSchedulerImpl;

// Pure CPU-only value-based hierarchical work scheduler for camera-prioritized
// octree traversal. Consumes immutable Task B camera snapshots and cell inputs
// through CameraPriorityEvaluator; never duplicates geometry math, never
// changes Task B comparator, never touches renderer/runtime/Vulkan/GPU/residency
// state, and never performs Task D representation/visibility transitions.
//
// Data organization:
//  - entries keyed by stable WorkIdentity (canonical Morton + layer + work ID);
//  - incremental pending evaluation set (sorted identity) and per-evaluation-
//    epoch hierarchical queues (visibility x detail-deficit bands, each bucket
//    ordered by CellPriority::comparePriority / operator< + identity tie);
//  - per-epoch fairness index ordered by deferred service age then Task B
//    comparator; deterministic frame budgets; bounded group hysteresis.
// No global per-frame sort is performed.
class HierarchicalWorkScheduler {
public:
    explicit HierarchicalWorkScheduler(
        const SchedulerConfig& config = SchedulerConfig{});
    ~HierarchicalWorkScheduler();

    HierarchicalWorkScheduler(const HierarchicalWorkScheduler&) = delete;
    HierarchicalWorkScheduler& operator=(const HierarchicalWorkScheduler&) =
        delete;
    HierarchicalWorkScheduler(HierarchicalWorkScheduler&&) = delete;
    HierarchicalWorkScheduler& operator=(HierarchicalWorkScheduler&&) = delete;

    SchedulerStatus configStatus() const;
    const SchedulerConfig& config() const;

    std::uint64_t generation() const;
    std::uint64_t frameIndex() const;

    // Registers one value candidate. expectedGeneration == 0 means current
    // generation; a non-zero mismatch returns StaleGeneration. Duplicate
    // identity, invalid identity, invalid parent/ancestry, invalid work class
    // or zero cost are rejected deterministically. Candidate cell's
    // fairnessAgeBucket is owned/reset by scheduler.
    SchedulerStatus insertCandidate(const WorkCandidateInput& candidate,
                                    std::uint64_t expectedGeneration = 0);

    // Explicit work lifecycle operations. expectedGeneration == 0 means
    // current generation; stale non-zero tokens are rejected.
    SchedulerStatus cancelWork(const WorkIdentity& identity,
                               std::uint64_t expectedGeneration = 0);
    SchedulerStatus completeWork(const WorkIdentity& identity,
                                 std::uint64_t expectedGeneration = 0);
    // Resumes Selected or Cancelled work as Pending for re-evaluation and
    // potential retained scheduling; duplicate dispatch is impossible.
    SchedulerStatus resumeWork(const WorkIdentity& identity,
                               std::uint64_t expectedGeneration = 0);

    // Incremental frame execution: evaluates pending/stale work within the
    // priority-evaluation budget, emits frontier expansion requests within
    // the expansion budget, selects/dispatches valid work within selection
    // and weighted dispatch budgets. No state changes on StaleGeneration,
    // InvalidConfiguration or InvalidSnapshot statuses.
    FrameScheduleResult beginFrame(const CameraPrioritySnapshot& snapshot,
                                   const FrameBudget& budget,
                                   std::uint64_t expectedGeneration = 0);

    std::optional<WorkItem> findWork(const WorkIdentity& identity) const;
    std::vector<WorkIdentity> childrenOf(const WorkIdentity& identity) const;

    // Diagnostics/queries (no ordering side effects).
    std::size_t workCount() const;
    std::size_t pendingCount() const;
    std::size_t queuedValidCount() const;
    std::uint64_t invalidWorkCount() const;

    // Clears all registered work, queues, fairness and hysteresis state while
    // keeping generation/frame counters and configuration.
    void clear();

    // Deterministically invalidates all active work/queues/hysteresis/fairness
    // and increments generation. Old non-zero generation tokens are rejected
    // as StaleGeneration; new candidates use the new current generation.
    void invalidateGeneration();

private:
    std::unique_ptr<HierarchicalWorkSchedulerImpl> impl_;
};
