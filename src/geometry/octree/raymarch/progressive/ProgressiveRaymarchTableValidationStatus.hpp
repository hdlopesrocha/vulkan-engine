#pragma once

#include <cstdint>

enum class ProgressiveRaymarchTableValidationStatus : std::uint8_t {
    Ok = 0,
    EmptyTable,
    TooManyRoots,
    RootIndexOutOfRange,
    InvalidRootKind,
    UnreachableNode,
    SharedOrCyclicNode,
    InvalidChildMask,
    InvalidChildBase,
    ChildOutOfRange,
    InvalidPrunedMask,
    InvalidChildType,
    LeafWithChildren,
    NonFiniteNode,
    InvalidChildCube,
    DepthExceeded
};

inline constexpr const char* progressiveRaymarchTableValidationStatusName(
    ProgressiveRaymarchTableValidationStatus status) {
    switch (status) {
        case ProgressiveRaymarchTableValidationStatus::Ok: return "Ok";
        case ProgressiveRaymarchTableValidationStatus::EmptyTable:
            return "EmptyTable";
        case ProgressiveRaymarchTableValidationStatus::TooManyRoots:
            return "TooManyRoots";
        case ProgressiveRaymarchTableValidationStatus::RootIndexOutOfRange:
            return "RootIndexOutOfRange";
        case ProgressiveRaymarchTableValidationStatus::InvalidRootKind:
            return "InvalidRootKind";
        case ProgressiveRaymarchTableValidationStatus::UnreachableNode:
            return "UnreachableNode";
        case ProgressiveRaymarchTableValidationStatus::SharedOrCyclicNode:
            return "SharedOrCyclicNode";
        case ProgressiveRaymarchTableValidationStatus::InvalidChildMask:
            return "InvalidChildMask";
        case ProgressiveRaymarchTableValidationStatus::InvalidChildBase:
            return "InvalidChildBase";
        case ProgressiveRaymarchTableValidationStatus::ChildOutOfRange:
            return "ChildOutOfRange";
        case ProgressiveRaymarchTableValidationStatus::InvalidPrunedMask:
            return "InvalidPrunedMask";
        case ProgressiveRaymarchTableValidationStatus::InvalidChildType:
            return "InvalidChildType";
        case ProgressiveRaymarchTableValidationStatus::LeafWithChildren:
            return "LeafWithChildren";
        case ProgressiveRaymarchTableValidationStatus::NonFiniteNode:
            return "NonFiniteNode";
        case ProgressiveRaymarchTableValidationStatus::InvalidChildCube:
            return "InvalidChildCube";
        case ProgressiveRaymarchTableValidationStatus::DepthExceeded:
            return "DepthExceeded";
    }
    return "Unknown";
}
