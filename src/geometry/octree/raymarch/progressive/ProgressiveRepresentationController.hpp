#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "src/geometry/octree/raymarch/progressive/NodeSetDelta.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveChildExpansion.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveChildGroup.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveDiagnostic.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveNode.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveNodeSet.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveRepresentationState.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveSourceIdentity.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveStatus.hpp"
#include "src/geometry/octree/traversal/WorkIdentity.hpp"

// CPU-only representation transition controller. Holds the current valid
// immutable ProgressiveNodeSet, optional staged candidate/delta and retained
// retired snapshots. No failure, rejection, cancellation, source invalidation,
// Task C scheduling event or budget exhaustion ever replaces or removes the
// current valid representation; only an explicit Eligible commit does.
class ProgressiveRepresentationController {
public:
    ProgressiveRepresentationController() = default;
    ProgressiveRepresentationController(ProgressiveNodeSet initial,
                                        ProgressiveSourceIdentity sourceIdentity);

    bool hasValidRepresentation() const;
    ProgressiveRepresentationState state() const { return state_; }
    const ProgressiveNodeSet& current() const { return current_; }
    const ProgressiveSourceIdentity& sourceIdentity() const {
        return sourceIdentity_;
    }
    const ProgressiveDiagnostic& lastDiagnostic() const {
        return lastDiagnostic_;
    }

    // Updates the caller-supplied source/content identity token. If a staged
    // candidate belongs to an incompatible source it is rejected; current
    // valid representation is untouched.
    ProgressiveStatus setSourceIdentity(ProgressiveSourceIdentity sourceIdentity);

    // Recovery path for a new content epoch/tree generation: installs a freshly
    // captured/validated base node set carrying the new source identity,
    // retiring the previous valid snapshot (never destroying it) and clearing
    // any incompatible staged candidate.
    ProgressiveStatus installFreshBase(
        const ProgressiveNodeSet& freshBase,
        ProgressiveSourceIdentity freshSource);

    ProgressiveStatus markDetailWanted(const WorkIdentity& parent);
    ProgressiveStatus markDataUnavailable(const WorkIdentity& parent);

    // Stages a complete direct-child replacement. Incomplete (loading/unknown)
    // classifications move to DataUnavailable and preserve current; stale or
    // invalid data move to Rejected and preserve current.
    ProgressiveStatus stageRefinement(
        const WorkIdentity& parent, const ProgressiveChildGroup& group,
        const std::vector<ProgressiveNode>& directChildRecords,
        const ProgressiveSourceIdentity& capturedSource);

    // Deterministic atomic batch refinement: validates one or more exact
    // parent expansions against current in canonical parent order, replaces
    // current only on complete success, retains the previous snapshot in
    // retiredSnapshots(), and leaves current valid on every failure.
    ProgressiveStatus applyRefinementBatch(
        const std::vector<ProgressiveChildExpansion>& expansions,
        const ProgressiveSourceIdentity& capturedSource);

    ProgressiveStatus evaluateEligibility(
        const ProgressiveSourceIdentity& currentSource);
    ProgressiveStatus commit(const ProgressiveSourceIdentity& currentSource);

    ProgressiveStatus rejectStaged();
    ProgressiveStatus cancelStaged();

    bool hasStagedCandidate() const { return hasStaged_; }
    const NodeSetDelta& stagedDelta() const { return stagedDelta_; }
    const ProgressiveNodeSet& stagedCandidate() const {
        return stagedCandidate_;
    }
    std::optional<WorkIdentity> detailTarget() const { return detailTarget_; }

    const std::vector<ProgressiveNodeSet>& retiredSnapshots() const {
        return retired_;
    }
    std::size_t retiredSnapshotCount() const { return retired_.size(); }
    const ProgressiveNodeSet* findRetired(const ProgressiveVersion& version) const;
    std::optional<ProgressiveRepresentationState> stateOfVersion(
        const ProgressiveVersion& version) const;

    // Explicit caller-controlled release of retained retired snapshots.
    void clearRetiredSnapshots() { retired_.clear(); }

private:
    ProgressiveRepresentationState baseState() const;
    void clearStaged();
    void setDiagnostic(ProgressiveStatus status,
                       const WorkIdentity& identity = WorkIdentity{},
                       std::int32_t slot = -1);

    ProgressiveNodeSet current_;
    ProgressiveSourceIdentity sourceIdentity_;
    ProgressiveRepresentationState state_ = ProgressiveRepresentationState::CoarseValid;
    bool hasPublished_ = false;
    bool hasStaged_ = false;
    ProgressiveNodeSet stagedCandidate_;
    NodeSetDelta stagedDelta_;
    std::optional<WorkIdentity> detailTarget_;
    std::vector<ProgressiveNodeSet> retired_;
    ProgressiveDiagnostic lastDiagnostic_;
};
