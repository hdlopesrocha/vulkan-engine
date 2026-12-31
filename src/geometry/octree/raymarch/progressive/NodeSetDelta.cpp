#include "src/geometry/octree/raymarch/progressive/NodeSetDelta.hpp"

#include <utility>

namespace {

void setDiagnostic(ProgressiveDiagnostic* diagnostic, ProgressiveStatus status,
                   const WorkIdentity& identity = WorkIdentity{},
                   std::int32_t slot = -1) {
    if (!diagnostic) return;
    diagnostic->clear();
    diagnostic->status = status;
    diagnostic->identity = identity;
    diagnostic->slot = slot;
}

}  // namespace

ProgressiveStatus NodeSetDelta::create(const ProgressiveNodeSet& base,
                                       const ProgressiveNodeSet& candidate,
                                       const WorkIdentity& parent,
                                       NodeSetDelta& out,
                                       ProgressiveDiagnostic* diagnostic) {
    if (!base.initialized_ || !candidate.initialized_) {
        setDiagnostic(diagnostic, ProgressiveStatus::NoCurrentRepresentation,
                      parent);
        return ProgressiveStatus::NoCurrentRepresentation;
    }
    const ProgressiveStatus baseStatus = base.validate(diagnostic);
    if (baseStatus != ProgressiveStatus::Ok) return baseStatus;
    const ProgressiveStatus candidateStatus = candidate.validate(diagnostic);
    if (candidateStatus != ProgressiveStatus::Ok) return candidateStatus;
    if (base.source_ != candidate.source_) {
        setDiagnostic(diagnostic, ProgressiveStatus::SourceMismatch, parent);
        return ProgressiveStatus::SourceMismatch;
    }
    if (base.roots_ != candidate.roots_) {
        setDiagnostic(diagnostic, ProgressiveStatus::InvalidDelta, parent);
        return ProgressiveStatus::InvalidDelta;
    }
    const ProgressiveNode* baseParent = base.findNode(parent);
    if (!baseParent) {
        setDiagnostic(diagnostic, ProgressiveStatus::MissingNode, parent);
        return ProgressiveStatus::MissingNode;
    }
    if (base.findChildGroup(parent) != nullptr) {
        setDiagnostic(diagnostic, ProgressiveStatus::ParentAlreadyExpanded,
                      parent);
        return ProgressiveStatus::ParentAlreadyExpanded;
    }
    if (baseParent->record.sourceLeaf) {
        setDiagnostic(diagnostic, ProgressiveStatus::ParentNotExpandable,
                      parent);
        return ProgressiveStatus::ParentNotExpandable;
    }
    const ProgressiveChildGroup* newGroup = candidate.findChildGroup(parent);
    if (!newGroup) {
        setDiagnostic(diagnostic, ProgressiveStatus::InvalidDelta, parent);
        return ProgressiveStatus::InvalidDelta;
    }
    const ProgressiveStatus groupStatus =
        newGroup->validateStructure(diagnostic);
    if (groupStatus != ProgressiveStatus::Ok) return groupStatus;

    std::vector<ProgressiveNode> changedNodes;
    std::vector<ProgressiveDeltaOperation> operations;
    operations.push_back(ProgressiveDeltaOperation{
        ProgressiveDeltaOperationKind::ReplaceDirectChildGroup, parent, -1});
    for (std::size_t slot = 0; slot < 8; ++slot) {
        if (newGroup->slotReadiness[slot] !=
            RefinementReadiness::ExactSurface)
            continue;
        const WorkIdentity& childIdentity = *newGroup->slotChild[slot];
        const ProgressiveNode* child = candidate.findNode(childIdentity);
        if (!child) {
            setDiagnostic(diagnostic, ProgressiveStatus::MissingNode,
                          childIdentity, static_cast<std::int32_t>(slot));
            return ProgressiveStatus::MissingNode;
        }
        changedNodes.push_back(*child);
        operations.push_back(ProgressiveDeltaOperation{
            ProgressiveDeltaOperationKind::InsertChildRecord, childIdentity,
            static_cast<std::int32_t>(slot)});
    }

    ProgressiveNodeSet expected;
    const ProgressiveStatus expandStatus = ProgressiveNodeSet::expandParentChildren(
        base, parent, *newGroup, changedNodes, expected, diagnostic);
    if (expandStatus != ProgressiveStatus::Ok) return expandStatus;
    if (!expected.sameContent(candidate)) {
        setDiagnostic(diagnostic, ProgressiveStatus::InvalidDelta, parent);
        return ProgressiveStatus::InvalidDelta;
    }

    NodeSetDelta delta;
    delta.initialized_ = true;
    delta.source_ = base.source_;
    delta.previousVersion_ = base.version_;
    delta.newVersion_ = candidate.version_;
    delta.parent_ = parent;
    delta.parentRecord_ = baseParent->record;
    delta.childGroup_ = *newGroup;
    delta.changedNodes_ = std::move(changedNodes);
    delta.operations_ = std::move(operations);
    delta.surfaceChildMask_ = newGroup->surfaceChildMask();
    delta.fallbackMask_ = newGroup->fallbackMask();
    delta.nonSurfaceTypeCodes_ = newGroup->childTypeCodes();
    delta.baseNodeCount_ = base.nodeCount();
    delta.baseRootCount_ = base.rootCount();
    out = std::move(delta);
    setDiagnostic(diagnostic, ProgressiveStatus::Ok, parent);
    return ProgressiveStatus::Ok;
}

ProgressiveStatus NodeSetDelta::validateAgainst(
    const ProgressiveNodeSet& base, const ProgressiveNodeSet* candidate,
    ProgressiveDiagnostic* diagnostic) const {
    if (!initialized_) {
        setDiagnostic(diagnostic, ProgressiveStatus::InvalidDelta);
        return ProgressiveStatus::InvalidDelta;
    }
    if (!base.initialized_) {
        setDiagnostic(diagnostic, ProgressiveStatus::NoCurrentRepresentation,
                      parent_);
        return ProgressiveStatus::NoCurrentRepresentation;
    }
    const ProgressiveStatus baseStatus = base.validate(diagnostic);
    if (baseStatus != ProgressiveStatus::Ok) return baseStatus;
    if (base.source_ != source_) {
        setDiagnostic(diagnostic, ProgressiveStatus::StaleSource, parent_);
        return ProgressiveStatus::StaleSource;
    }
    if (base.version_ != previousVersion_) {
        setDiagnostic(diagnostic, ProgressiveStatus::StaleBaseVersion,
                      parent_);
        return ProgressiveStatus::StaleBaseVersion;
    }
    if (base.nodeCount() != baseNodeCount_ ||
        base.rootCount() != baseRootCount_) {
        setDiagnostic(diagnostic, ProgressiveStatus::StaleBaseVersion,
                      parent_);
        return ProgressiveStatus::StaleBaseVersion;
    }
    const ProgressiveNode* baseParent = base.findNode(parent_);
    if (!baseParent) {
        setDiagnostic(diagnostic, ProgressiveStatus::MissingNode, parent_);
        return ProgressiveStatus::MissingNode;
    }
    if (!(baseParent->record == parentRecord_)) {
        setDiagnostic(diagnostic, ProgressiveStatus::StaleBaseVersion,
                      parent_);
        return ProgressiveStatus::StaleBaseVersion;
    }
    if (base.findChildGroup(parent_) != nullptr) {
        setDiagnostic(diagnostic, ProgressiveStatus::ParentAlreadyExpanded,
                      parent_);
        return ProgressiveStatus::ParentAlreadyExpanded;
    }
    const ProgressiveStatus groupStatus =
        childGroup_.validateStructure(diagnostic);
    if (groupStatus != ProgressiveStatus::Ok) return groupStatus;
    if (childGroup_.surfaceChildMask() != surfaceChildMask_ ||
        childGroup_.fallbackMask() != fallbackMask_) {
        setDiagnostic(diagnostic, ProgressiveStatus::InvalidDelta, parent_);
        return ProgressiveStatus::InvalidDelta;
    }
    ProgressiveNodeSet expected;
    const ProgressiveStatus expandStatus =
        ProgressiveNodeSet::expandParentChildren(base, parent_, childGroup_,
                                                 changedNodes_, expected,
                                                 diagnostic);
    if (expandStatus != ProgressiveStatus::Ok) return expandStatus;
    if (expected.version_ != newVersion_) {
        setDiagnostic(diagnostic, ProgressiveStatus::StaleBaseVersion,
                      parent_);
        return ProgressiveStatus::StaleBaseVersion;
    }
    if (candidate != nullptr) {
        if (!candidate->initialized_ ||
            !expected.sameContent(*candidate)) {
            setDiagnostic(diagnostic, ProgressiveStatus::InvalidDelta,
                          parent_);
            return ProgressiveStatus::InvalidDelta;
        }
    }
    setDiagnostic(diagnostic, ProgressiveStatus::Ok, parent_);
    return ProgressiveStatus::Ok;
}

ProgressiveStatus NodeSetDelta::apply(const ProgressiveNodeSet& base,
                                      ProgressiveNodeSet& out,
                                      ProgressiveDiagnostic* diagnostic) const {
    const ProgressiveStatus status =
        validateAgainst(base, nullptr, diagnostic);
    if (status != ProgressiveStatus::Ok) return status;
    ProgressiveNodeSet result;
    const ProgressiveStatus expandStatus =
        ProgressiveNodeSet::expandParentChildren(base, parent_, childGroup_,
                                                 changedNodes_, result,
                                                 diagnostic);
    if (expandStatus != ProgressiveStatus::Ok) return expandStatus;
    if (result.version_ != newVersion_) {
        setDiagnostic(diagnostic, ProgressiveStatus::StaleBaseVersion,
                      parent_);
        return ProgressiveStatus::StaleBaseVersion;
    }
    out = std::move(result);
    return ProgressiveStatus::Ok;
}
