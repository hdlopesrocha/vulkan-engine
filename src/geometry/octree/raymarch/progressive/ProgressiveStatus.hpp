#pragma once

#include <cstdint>

// Typed status/diagnostics for Task D progressive LOD refinement, immutable
// node sets, deltas, source capture, controller transitions and table bridge.
enum class ProgressiveStatus : std::uint8_t {
    Ok = 0,
    InvalidArgument,
    InvalidSourceIdentity,
    InvalidRecord,
    NonFiniteRecord,
    InvalidBounds,
    InvalidRoot,
    DuplicateRoot,
    MissingRoot,
    RootNotSurface,
    DuplicateNode,
    MissingNode,
    InvalidIdentity,
    InvalidParent,
    InvalidChildGroup,
    IncompleteChildGroup,
    UnknownChildClassification,
    StaleChildSource,
    InvalidChildData,
    InvalidChildSlot,
    DuplicateChildSlot,
    InvalidChildMorton,
    InvalidChildBounds,
    NonDyadicChildBounds,
    MissingChildRecord,
    UnexpectedChildRecord,
    UnreachableNode,
    DuplicateChildReference,
    ParentAlreadyExpanded,
    ParentNotExpandable,
    InvalidDelta,
    StaleBaseVersion,
    StaleSource,
    SourceMismatch,
    NodeCapExceeded,
    RootCapExceeded,
    NoCurrentRepresentation,
    NoStagedCandidate,
    NotEligible,
    InvalidState,
    TableBuildFailed
};

inline constexpr const char* progressiveStatusName(ProgressiveStatus status) {
    switch (status) {
        case ProgressiveStatus::Ok: return "Ok";
        case ProgressiveStatus::InvalidArgument: return "InvalidArgument";
        case ProgressiveStatus::InvalidSourceIdentity: return "InvalidSourceIdentity";
        case ProgressiveStatus::InvalidRecord: return "InvalidRecord";
        case ProgressiveStatus::NonFiniteRecord: return "NonFiniteRecord";
        case ProgressiveStatus::InvalidBounds: return "InvalidBounds";
        case ProgressiveStatus::InvalidRoot: return "InvalidRoot";
        case ProgressiveStatus::DuplicateRoot: return "DuplicateRoot";
        case ProgressiveStatus::MissingRoot: return "MissingRoot";
        case ProgressiveStatus::RootNotSurface: return "RootNotSurface";
        case ProgressiveStatus::DuplicateNode: return "DuplicateNode";
        case ProgressiveStatus::MissingNode: return "MissingNode";
        case ProgressiveStatus::InvalidIdentity: return "InvalidIdentity";
        case ProgressiveStatus::InvalidParent: return "InvalidParent";
        case ProgressiveStatus::InvalidChildGroup: return "InvalidChildGroup";
        case ProgressiveStatus::IncompleteChildGroup:
            return "IncompleteChildGroup";
        case ProgressiveStatus::UnknownChildClassification:
            return "UnknownChildClassification";
        case ProgressiveStatus::StaleChildSource: return "StaleChildSource";
        case ProgressiveStatus::InvalidChildData: return "InvalidChildData";
        case ProgressiveStatus::InvalidChildSlot: return "InvalidChildSlot";
        case ProgressiveStatus::DuplicateChildSlot:
            return "DuplicateChildSlot";
        case ProgressiveStatus::InvalidChildMorton:
            return "InvalidChildMorton";
        case ProgressiveStatus::InvalidChildBounds:
            return "InvalidChildBounds";
        case ProgressiveStatus::NonDyadicChildBounds:
            return "NonDyadicChildBounds";
        case ProgressiveStatus::MissingChildRecord:
            return "MissingChildRecord";
        case ProgressiveStatus::UnexpectedChildRecord:
            return "UnexpectedChildRecord";
        case ProgressiveStatus::UnreachableNode: return "UnreachableNode";
        case ProgressiveStatus::DuplicateChildReference:
            return "DuplicateChildReference";
        case ProgressiveStatus::ParentAlreadyExpanded:
            return "ParentAlreadyExpanded";
        case ProgressiveStatus::ParentNotExpandable:
            return "ParentNotExpandable";
        case ProgressiveStatus::InvalidDelta: return "InvalidDelta";
        case ProgressiveStatus::StaleBaseVersion: return "StaleBaseVersion";
        case ProgressiveStatus::StaleSource: return "StaleSource";
        case ProgressiveStatus::SourceMismatch: return "SourceMismatch";
        case ProgressiveStatus::NodeCapExceeded: return "NodeCapExceeded";
        case ProgressiveStatus::RootCapExceeded: return "RootCapExceeded";
        case ProgressiveStatus::NoCurrentRepresentation:
            return "NoCurrentRepresentation";
        case ProgressiveStatus::NoStagedCandidate:
            return "NoStagedCandidate";
        case ProgressiveStatus::NotEligible: return "NotEligible";
        case ProgressiveStatus::InvalidState: return "InvalidState";
        case ProgressiveStatus::TableBuildFailed: return "TableBuildFailed";
    }
    return "Unknown";
}
