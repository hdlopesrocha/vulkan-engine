#pragma once

#include <cstdint>
#include <optional>

#include "src/geometry/octree/traversal/CellPriority.hpp"
#include "src/geometry/octree/traversal/CellPriorityInput.hpp"
#include "src/geometry/octree/traversal/FairnessState.hpp"
#include "src/geometry/octree/traversal/HysteresisState.hpp"
#include "src/geometry/octree/traversal/WorkClass.hpp"
#include "src/geometry/octree/traversal/WorkIdentity.hpp"
#include "src/geometry/octree/traversal/WorkState.hpp"

struct HierarchicalWorkSchedulerImpl;

// Immutable value snapshot of one registered work item. No pointers,
// allocator handles, live octree references or mutable scheduler internals
// escape. Returned in FrameScheduleResult selections/expansion requests and by
// scheduler queries.
class WorkItem {
public:
    WorkItem() = default;

    WorkIdentity identity() const { return identity_; }
    bool hasParent() const { return parent_.has_value(); }
    std::optional<WorkIdentity> parentIdentity() const { return parent_; }
    std::uint32_t childCount() const { return childCount_; }
    WorkState state() const { return state_; }
    WorkClass workClass() const { return workClass_; }
    std::uint32_t estimatedCostUnits() const { return estimatedCostUnits_; }
    const CellPriorityInput& cellInput() const { return cellInput_; }
    const CellPriority& priority() const { return priority_; }
    bool hasEvaluatedPriority() const { return hasEvaluatedPriority_; }
    FairnessState fairnessState() const { return fairness_; }
    HysteresisState hysteresisState() const { return hysteresis_; }
    std::uint64_t generation() const { return generation_; }
    std::uint64_t revision() const { return revision_; }
    bool expandable() const { return expandable_; }
    bool expansionRequested() const { return expansionRequested_; }

private:
    friend struct HierarchicalWorkSchedulerImpl;
    friend class HierarchicalWorkScheduler;

    WorkIdentity identity_;
    std::optional<WorkIdentity> parent_;
    std::uint32_t childCount_ = 0u;
    WorkState state_ = WorkState::Pending;
    WorkClass workClass_ = WorkClass::Node;
    std::uint32_t estimatedCostUnits_ = 1u;
    CellPriorityInput cellInput_;
    CellPriority priority_;
    bool hasEvaluatedPriority_ = false;
    FairnessState fairness_;
    HysteresisState hysteresis_;
    std::uint64_t generation_ = 0u;
    std::uint64_t revision_ = 0u;
    bool expandable_ = false;
    bool expansionRequested_ = false;
};
