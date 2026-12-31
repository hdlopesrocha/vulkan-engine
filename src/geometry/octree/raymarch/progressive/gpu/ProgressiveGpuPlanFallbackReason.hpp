#pragma once

#include <cstdint>

enum class ProgressiveGpuPlanFallbackReason : std::uint8_t {
    None = 0,
    InitialUpload,
    FreshBase,
    NoBaseRepresentation,
    EmptyTarget,
    CapacityGrowth,
    NodeCountChanged,
    RootCountChanged,
    StructuralChange,
    TooManyIncrementalRanges,
    ChangedByteFractionThreshold,
    InvalidTarget
};

inline constexpr const char* progressiveGpuPlanFallbackReasonName(
    ProgressiveGpuPlanFallbackReason reason) {
    switch (reason) {
        case ProgressiveGpuPlanFallbackReason::None: return "None";
        case ProgressiveGpuPlanFallbackReason::InitialUpload:
            return "InitialUpload";
        case ProgressiveGpuPlanFallbackReason::FreshBase: return "FreshBase";
        case ProgressiveGpuPlanFallbackReason::NoBaseRepresentation:
            return "NoBaseRepresentation";
        case ProgressiveGpuPlanFallbackReason::EmptyTarget: return "EmptyTarget";
        case ProgressiveGpuPlanFallbackReason::CapacityGrowth:
            return "CapacityGrowth";
        case ProgressiveGpuPlanFallbackReason::NodeCountChanged:
            return "NodeCountChanged";
        case ProgressiveGpuPlanFallbackReason::RootCountChanged:
            return "RootCountChanged";
        case ProgressiveGpuPlanFallbackReason::StructuralChange:
            return "StructuralChange";
        case ProgressiveGpuPlanFallbackReason::TooManyIncrementalRanges:
            return "TooManyIncrementalRanges";
        case ProgressiveGpuPlanFallbackReason::ChangedByteFractionThreshold:
            return "ChangedByteFractionThreshold";
        case ProgressiveGpuPlanFallbackReason::InvalidTarget:
            return "InvalidTarget";
    }
    return "Unknown";
}
