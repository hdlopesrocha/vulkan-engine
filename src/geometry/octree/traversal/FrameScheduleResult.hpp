#pragma once

#include <cstdint>
#include <vector>

#include "src/geometry/octree/traversal/FrameBudget.hpp"
#include "src/geometry/octree/traversal/SchedulerStatus.hpp"
#include "src/geometry/octree/traversal/WorkItem.hpp"

struct HierarchicalWorkSchedulerImpl;

// Immutable value result of one HierarchicalWorkScheduler::beginFrame call.
// Counter semantics (all per frame unless stated):
//  - candidatesExamined: evaluation candidates examined from pending-new and
//    stale-refresh sources (including skipped stale identities).
//  - candidatesEvaluated: Task B CameraPriorityEvaluator::evaluate calls made.
//  - frontierExpansions: expansion requests emitted (parent remains queued;
//    this is frontier/discovery, not Task D representation publication).
//  - selectedItems: selected valid work dispatched this frame (size of
//    selected()).
//  - deferredItems: pending-new + valid queued work remaining after the frame
//    (not selected this frame, not terminal/invalid).
//  - invalidItems: Task B evaluations that produced an invalid CellPriority
//    during this frame; invalid results are never dispatched.
//  - initialBudget is the caller's budget; consumedBudget counts actual
//    operations (even for unlimited fields); remainingBudget is
//    max(0, initial-consumed) for finite fields and kUnlimited for unlimited
//    fields.
//  - exhausted flags mean a finite budget was exhausted/reached (including a
//    zero limit), or dispatch could not fit the next valid candidate's cost;
//    kUnlimited never reports exhausted.
class FrameScheduleResult {
public:
    FrameScheduleResult() = default;

    SchedulerStatus status() const { return status_; }
    bool snapshotValid() const { return snapshotValid_; }
    std::uint64_t schedulerGeneration() const { return schedulerGeneration_; }
    std::uint64_t frameIndex() const { return frameIndex_; }
    std::uint64_t snapshotId() const { return snapshotId_; }
    FrameBudget initialBudget() const { return initialBudget_; }
    FrameBudget consumedBudget() const { return consumedBudget_; }
    FrameBudget remainingBudget() const { return remainingBudget_; }

    std::uint64_t candidatesExamined() const { return candidatesExamined_; }
    std::uint64_t candidatesEvaluated() const { return candidatesEvaluated_; }
    std::uint64_t frontierExpansions() const { return frontierExpansions_; }
    std::uint64_t selectedItemCount() const { return selected_.size(); }
    std::uint64_t deferredItems() const { return deferredItems_; }
    std::uint64_t invalidItems() const { return invalidItems_; }

    bool priorityEvaluationExhausted() const {
        return priorityEvaluationExhausted_;
    }
    bool frontierExpansionExhausted() const {
        return frontierExpansionExhausted_;
    }
    bool workSelectionExhausted() const { return workSelectionExhausted_; }
    bool dispatchExhausted() const { return dispatchExhausted_; }

    const std::vector<WorkItem>& selected() const { return selected_; }
    const std::vector<WorkItem>& expansionRequests() const {
        return expansionRequests_;
    }

private:
    friend struct HierarchicalWorkSchedulerImpl;

    SchedulerStatus status_ = SchedulerStatus::InvalidArgument;
    bool snapshotValid_ = false;
    std::uint64_t schedulerGeneration_ = 0u;
    std::uint64_t frameIndex_ = 0u;
    std::uint64_t snapshotId_ = 0u;
    FrameBudget initialBudget_ = FrameBudget::zero();
    FrameBudget consumedBudget_ = FrameBudget::zero();
    FrameBudget remainingBudget_ = FrameBudget::zero();
    std::uint64_t candidatesExamined_ = 0u;
    std::uint64_t candidatesEvaluated_ = 0u;
    std::uint64_t frontierExpansions_ = 0u;
    std::uint64_t deferredItems_ = 0u;
    std::uint64_t invalidItems_ = 0u;
    bool priorityEvaluationExhausted_ = false;
    bool frontierExpansionExhausted_ = false;
    bool workSelectionExhausted_ = false;
    bool dispatchExhausted_ = false;
    std::vector<WorkItem> selected_;
    std::vector<WorkItem> expansionRequests_;
};
