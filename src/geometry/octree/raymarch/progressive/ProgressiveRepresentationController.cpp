#include "src/geometry/octree/raymarch/progressive/ProgressiveRepresentationController.hpp"

#include <utility>

ProgressiveRepresentationController::ProgressiveRepresentationController(
    ProgressiveNodeSet initial, ProgressiveSourceIdentity sourceIdentity)
    : current_(std::move(initial)),
      sourceIdentity_(sourceIdentity),
      state_(ProgressiveRepresentationState::CoarseValid) {
    if (current_.initialized()) {
        const ProgressiveStatus status = current_.validate(&lastDiagnostic_);
        if (status != ProgressiveStatus::Ok) {
            current_ = ProgressiveNodeSet{};
            state_ = ProgressiveRepresentationState::Rejected;
        }
    } else {
        current_ = ProgressiveNodeSet{};
        state_ = ProgressiveRepresentationState::Rejected;
    }
}

bool ProgressiveRepresentationController::hasValidRepresentation() const {
    return current_.initialized();
}

ProgressiveRepresentationState
ProgressiveRepresentationController::baseState() const {
    if (!hasPublished_) return ProgressiveRepresentationState::CoarseValid;
    return ProgressiveRepresentationState::Published;
}

void ProgressiveRepresentationController::clearStaged() {
    hasStaged_ = false;
    stagedCandidate_ = ProgressiveNodeSet{};
    stagedDelta_ = NodeSetDelta{};
}

void ProgressiveRepresentationController::setDiagnostic(
    ProgressiveStatus status, const WorkIdentity& identity,
    std::int32_t slot) {
    lastDiagnostic_.clear();
    lastDiagnostic_.status = status;
    lastDiagnostic_.identity = identity;
    lastDiagnostic_.slot = slot;
}

ProgressiveStatus ProgressiveRepresentationController::setSourceIdentity(
    ProgressiveSourceIdentity sourceIdentity) {
    sourceIdentity_ = sourceIdentity;
    if (hasStaged_ &&
        stagedDelta_.sourceIdentity() != sourceIdentity_) {
        clearStaged();
        state_ = ProgressiveRepresentationState::Rejected;
        setDiagnostic(ProgressiveStatus::StaleSource);
        return ProgressiveStatus::StaleSource;
    }
    setDiagnostic(ProgressiveStatus::Ok);
    return ProgressiveStatus::Ok;
}

ProgressiveStatus ProgressiveRepresentationController::installFreshBase(
    const ProgressiveNodeSet& freshBase,
    ProgressiveSourceIdentity freshSource) {
    if (!freshBase.initialized()) {
        setDiagnostic(ProgressiveStatus::NoCurrentRepresentation);
        return ProgressiveStatus::NoCurrentRepresentation;
    }
    if (freshBase.sourceIdentity() != freshSource) {
        setDiagnostic(ProgressiveStatus::SourceMismatch);
        return ProgressiveStatus::SourceMismatch;
    }
    const ProgressiveStatus status = freshBase.validate(&lastDiagnostic_);
    if (status != ProgressiveStatus::Ok) return status;
    if (current_.initialized()) retired_.push_back(current_);
    current_ = freshBase;
    sourceIdentity_ = freshSource;
    clearStaged();
    detailTarget_.reset();
    hasPublished_ = true;
    state_ = ProgressiveRepresentationState::Published;
    setDiagnostic(ProgressiveStatus::Ok);
    return ProgressiveStatus::Ok;
}

ProgressiveStatus ProgressiveRepresentationController::markDetailWanted(
    const WorkIdentity& parent) {
    if (!current_.initialized()) {
        setDiagnostic(ProgressiveStatus::NoCurrentRepresentation, parent);
        return ProgressiveStatus::NoCurrentRepresentation;
    }
    if (hasStaged_) {
        setDiagnostic(ProgressiveStatus::InvalidState, parent);
        return ProgressiveStatus::InvalidState;
    }
    const ProgressiveNode* node = current_.findNode(parent);
    if (!node) {
        setDiagnostic(ProgressiveStatus::MissingNode, parent);
        return ProgressiveStatus::MissingNode;
    }
    if (node->record.sourceLeaf) {
        setDiagnostic(ProgressiveStatus::ParentNotExpandable, parent);
        return ProgressiveStatus::ParentNotExpandable;
    }
    if (current_.findChildGroup(parent) != nullptr) {
        setDiagnostic(ProgressiveStatus::ParentAlreadyExpanded, parent);
        return ProgressiveStatus::ParentAlreadyExpanded;
    }
    detailTarget_ = parent;
    state_ = ProgressiveRepresentationState::DetailWanted;
    setDiagnostic(ProgressiveStatus::Ok, parent);
    return ProgressiveStatus::Ok;
}

ProgressiveStatus ProgressiveRepresentationController::markDataUnavailable(
    const WorkIdentity& parent) {
    if (!current_.initialized()) {
        setDiagnostic(ProgressiveStatus::NoCurrentRepresentation, parent);
        return ProgressiveStatus::NoCurrentRepresentation;
    }
    if (!current_.findNode(parent)) {
        setDiagnostic(ProgressiveStatus::MissingNode, parent);
        return ProgressiveStatus::MissingNode;
    }
    detailTarget_ = parent;
    state_ = ProgressiveRepresentationState::DataUnavailable;
    setDiagnostic(ProgressiveStatus::Ok, parent);
    return ProgressiveStatus::Ok;
}

ProgressiveStatus ProgressiveRepresentationController::stageRefinement(
    const WorkIdentity& parent, const ProgressiveChildGroup& group,
    const std::vector<ProgressiveNode>& directChildRecords,
    const ProgressiveSourceIdentity& capturedSource) {
    if (!current_.initialized()) {
        setDiagnostic(ProgressiveStatus::NoCurrentRepresentation, parent);
        return ProgressiveStatus::NoCurrentRepresentation;
    }
    if (capturedSource != sourceIdentity_) {
        clearStaged();
        state_ = ProgressiveRepresentationState::Rejected;
        setDiagnostic(ProgressiveStatus::StaleSource, parent);
        return ProgressiveStatus::StaleSource;
    }
    const ProgressiveNode* parentNode = current_.findNode(parent);
    if (!parentNode) {
        clearStaged();
        state_ = ProgressiveRepresentationState::Rejected;
        setDiagnostic(ProgressiveStatus::MissingNode, parent);
        return ProgressiveStatus::MissingNode;
    }
    if (parentNode->record.sourceLeaf) {
        clearStaged();
        state_ = ProgressiveRepresentationState::Rejected;
        setDiagnostic(ProgressiveStatus::ParentNotExpandable, parent);
        return ProgressiveStatus::ParentNotExpandable;
    }
    if (current_.findChildGroup(parent) != nullptr) {
        clearStaged();
        state_ = ProgressiveRepresentationState::Rejected;
        setDiagnostic(ProgressiveStatus::ParentAlreadyExpanded, parent);
        return ProgressiveStatus::ParentAlreadyExpanded;
    }
    if (!(group.parent == parent)) {
        clearStaged();
        state_ = ProgressiveRepresentationState::Rejected;
        setDiagnostic(ProgressiveStatus::InvalidParent, parent);
        return ProgressiveStatus::InvalidParent;
    }
    ProgressiveDiagnostic groupDiagnostic;
    const ProgressiveStatus groupStatus =
        group.validateStructure(&groupDiagnostic);
    if (groupStatus != ProgressiveStatus::Ok) {
        clearStaged();
        if (groupStatus == ProgressiveStatus::IncompleteChildGroup) {
            detailTarget_ = parent;
            state_ = ProgressiveRepresentationState::DataUnavailable;
        } else {
            state_ = ProgressiveRepresentationState::Rejected;
        }
        lastDiagnostic_ = groupDiagnostic;
        if (!lastDiagnostic_.identity.valid())
            lastDiagnostic_.identity = parent;
        return groupStatus;
    }

    ProgressiveNodeSet candidate;
    ProgressiveDiagnostic expandDiagnostic;
    const ProgressiveStatus expandStatus =
        ProgressiveNodeSet::expandParentChildren(
            current_, parent, group, directChildRecords, candidate,
            &expandDiagnostic);
    if (expandStatus != ProgressiveStatus::Ok) {
        clearStaged();
        state_ = ProgressiveRepresentationState::Rejected;
        lastDiagnostic_ = expandDiagnostic;
        if (!lastDiagnostic_.identity.valid())
            lastDiagnostic_.identity = parent;
        return expandStatus;
    }
    NodeSetDelta delta;
    ProgressiveDiagnostic deltaDiagnostic;
    const ProgressiveStatus deltaStatus =
        NodeSetDelta::create(current_, candidate, parent, delta,
                             &deltaDiagnostic);
    if (deltaStatus != ProgressiveStatus::Ok) {
        clearStaged();
        state_ = ProgressiveRepresentationState::Rejected;
        lastDiagnostic_ = deltaDiagnostic;
        if (!lastDiagnostic_.identity.valid())
            lastDiagnostic_.identity = parent;
        return deltaStatus;
    }
    stagedCandidate_ = std::move(candidate);
    stagedDelta_ = std::move(delta);
    hasStaged_ = true;
    detailTarget_ = parent;
    state_ = ProgressiveRepresentationState::Staged;
    setDiagnostic(ProgressiveStatus::Ok, parent);
    return ProgressiveStatus::Ok;
}

ProgressiveStatus ProgressiveRepresentationController::applyRefinementBatch(
    const std::vector<ProgressiveChildExpansion>& expansions,
    const ProgressiveSourceIdentity& capturedSource) {
    if (!current_.initialized()) {
        setDiagnostic(ProgressiveStatus::NoCurrentRepresentation);
        return ProgressiveStatus::NoCurrentRepresentation;
    }
    if (capturedSource != sourceIdentity_ ||
        current_.sourceIdentity() != sourceIdentity_) {
        clearStaged();
        state_ = ProgressiveRepresentationState::Rejected;
        setDiagnostic(ProgressiveStatus::StaleSource);
        return ProgressiveStatus::StaleSource;
    }
    if (expansions.empty()) {
        setDiagnostic(ProgressiveStatus::InvalidArgument);
        return ProgressiveStatus::InvalidArgument;
    }
    ProgressiveNodeSet candidate;
    ProgressiveDiagnostic expandDiagnostic;
    const ProgressiveStatus expandStatus =
        ProgressiveNodeSet::expandParentChildrenBatch(
            current_, expansions, candidate, &expandDiagnostic);
    if (expandStatus != ProgressiveStatus::Ok) {
        clearStaged();
        if (expandStatus == ProgressiveStatus::IncompleteChildGroup) {
            state_ = ProgressiveRepresentationState::DataUnavailable;
        } else {
            state_ = ProgressiveRepresentationState::Rejected;
        }
        lastDiagnostic_ = expandDiagnostic;
        return expandStatus;
    }
    if (candidate.sourceIdentity() != sourceIdentity_) {
        clearStaged();
        state_ = ProgressiveRepresentationState::Rejected;
        setDiagnostic(ProgressiveStatus::StaleSource);
        return ProgressiveStatus::StaleSource;
    }
    retired_.push_back(std::move(current_));
    current_ = std::move(candidate);
    clearStaged();
    WorkIdentity detailTarget = expansions.front().group.parent;
    for (const ProgressiveChildExpansion& expansion : expansions) {
        if (detailTarget < expansion.group.parent)
            detailTarget = expansion.group.parent;
    }
    detailTarget_ = detailTarget;
    hasPublished_ = true;
    state_ = ProgressiveRepresentationState::Published;
    setDiagnostic(ProgressiveStatus::Ok, detailTarget_.value_or(WorkIdentity{}));
    return ProgressiveStatus::Ok;
}

ProgressiveStatus ProgressiveRepresentationController::evaluateEligibility(
    const ProgressiveSourceIdentity& currentSource) {
    if (!hasStaged_) {
        setDiagnostic(ProgressiveStatus::NoStagedCandidate);
        return ProgressiveStatus::NoStagedCandidate;
    }
    if (currentSource != sourceIdentity_ ||
        stagedDelta_.sourceIdentity() != sourceIdentity_) {
        const WorkIdentity parent = stagedDelta_.parent();
        clearStaged();
        state_ = ProgressiveRepresentationState::Rejected;
        setDiagnostic(ProgressiveStatus::StaleSource, parent);
        return ProgressiveStatus::StaleSource;
    }
    ProgressiveDiagnostic diagnostic;
    const ProgressiveStatus status = stagedDelta_.validateAgainst(
        current_, &stagedCandidate_, &diagnostic);
    if (status != ProgressiveStatus::Ok) {
        clearStaged();
        state_ = ProgressiveRepresentationState::Rejected;
        lastDiagnostic_ = diagnostic;
        if (!lastDiagnostic_.identity.valid())
            lastDiagnostic_.identity = detailTarget_.value_or(WorkIdentity{});
        return status;
    }
    state_ = ProgressiveRepresentationState::Eligible;
    setDiagnostic(ProgressiveStatus::Ok, stagedDelta_.parent());
    return ProgressiveStatus::Ok;
}

ProgressiveStatus ProgressiveRepresentationController::commit(
    const ProgressiveSourceIdentity& currentSource) {
    if (!hasStaged_ ||
        (state_ != ProgressiveRepresentationState::Eligible &&
         state_ != ProgressiveRepresentationState::Staged)) {
        setDiagnostic(ProgressiveStatus::NotEligible);
        return ProgressiveStatus::NotEligible;
    }
    if (state_ != ProgressiveRepresentationState::Eligible) {
        setDiagnostic(ProgressiveStatus::NotEligible, stagedDelta_.parent());
        return ProgressiveStatus::NotEligible;
    }
    if (currentSource != sourceIdentity_ ||
        stagedDelta_.sourceIdentity() != sourceIdentity_) {
        const WorkIdentity parent = stagedDelta_.parent();
        clearStaged();
        state_ = ProgressiveRepresentationState::Rejected;
        setDiagnostic(ProgressiveStatus::StaleSource, parent);
        return ProgressiveStatus::StaleSource;
    }
    ProgressiveDiagnostic diagnostic;
    const ProgressiveStatus status = stagedDelta_.validateAgainst(
        current_, &stagedCandidate_, &diagnostic);
    if (status != ProgressiveStatus::Ok) {
        clearStaged();
        state_ = ProgressiveRepresentationState::Rejected;
        lastDiagnostic_ = diagnostic;
        if (!lastDiagnostic_.identity.valid())
            lastDiagnostic_.identity = detailTarget_.value_or(WorkIdentity{});
        return status;
    }
    retired_.push_back(std::move(current_));
    current_ = std::move(stagedCandidate_);
    stagedCandidate_ = ProgressiveNodeSet{};
    stagedDelta_ = NodeSetDelta{};
    hasStaged_ = false;
    hasPublished_ = true;
    state_ = ProgressiveRepresentationState::Published;
    setDiagnostic(ProgressiveStatus::Ok,
                  detailTarget_.value_or(WorkIdentity{}));
    return ProgressiveStatus::Ok;
}

ProgressiveStatus ProgressiveRepresentationController::rejectStaged() {
    if (!hasStaged_) {
        setDiagnostic(ProgressiveStatus::NoStagedCandidate);
        return ProgressiveStatus::NoStagedCandidate;
    }
    const WorkIdentity parent = stagedDelta_.parent();
    clearStaged();
    state_ = ProgressiveRepresentationState::Rejected;
    setDiagnostic(ProgressiveStatus::InvalidDelta, parent);
    return ProgressiveStatus::Ok;
}

ProgressiveStatus ProgressiveRepresentationController::cancelStaged() {
    clearStaged();
    detailTarget_.reset();
    state_ = baseState();
    setDiagnostic(ProgressiveStatus::Ok);
    return ProgressiveStatus::Ok;
}

const ProgressiveNodeSet* ProgressiveRepresentationController::findRetired(
    const ProgressiveVersion& version) const {
    for (const ProgressiveNodeSet& snapshot : retired_) {
        if (snapshot.version() == version) return &snapshot;
    }
    return nullptr;
}

std::optional<ProgressiveRepresentationState>
ProgressiveRepresentationController::stateOfVersion(
    const ProgressiveVersion& version) const {
    if (current_.initialized() && current_.version() == version) {
        if (state_ == ProgressiveRepresentationState::Retired ||
            state_ == ProgressiveRepresentationState::Rejected)
            return state_;
        return baseState();
    }
    if (findRetired(version) != nullptr)
        return ProgressiveRepresentationState::Retired;
    if (hasStaged_ && stagedCandidate_.version() == version) {
        if (state_ == ProgressiveRepresentationState::Eligible)
            return ProgressiveRepresentationState::Eligible;
        return ProgressiveRepresentationState::Staged;
    }
    return std::nullopt;
}
