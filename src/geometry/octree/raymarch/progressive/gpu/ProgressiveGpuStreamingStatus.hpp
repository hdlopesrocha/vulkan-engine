#pragma once

#include <cstdint>

enum class ProgressiveGpuStreamingStatus : std::uint8_t {
    Ok = 0,
    NoOp,
    InvalidArgument,
    InvalidSource,
    StaleSource,
    FreshBaseRequired,
    InvalidNodeSet,
    TableBuildFailed,
    InvalidPlan,
    BudgetBlocked,
    StagingCapExceeded,
    UploadTooLarge,
    PendingLimitReached,
    UnknownBatch,
    UploadFailed,
    RetiredCapReached,
    InvalidState
};

inline constexpr const char* progressiveGpuStreamingStatusName(
    ProgressiveGpuStreamingStatus status) {
    switch (status) {
        case ProgressiveGpuStreamingStatus::Ok: return "Ok";
        case ProgressiveGpuStreamingStatus::NoOp: return "NoOp";
        case ProgressiveGpuStreamingStatus::InvalidArgument:
            return "InvalidArgument";
        case ProgressiveGpuStreamingStatus::InvalidSource: return "InvalidSource";
        case ProgressiveGpuStreamingStatus::StaleSource: return "StaleSource";
        case ProgressiveGpuStreamingStatus::FreshBaseRequired:
            return "FreshBaseRequired";
        case ProgressiveGpuStreamingStatus::InvalidNodeSet:
            return "InvalidNodeSet";
        case ProgressiveGpuStreamingStatus::TableBuildFailed:
            return "TableBuildFailed";
        case ProgressiveGpuStreamingStatus::InvalidPlan: return "InvalidPlan";
        case ProgressiveGpuStreamingStatus::BudgetBlocked:
            return "BudgetBlocked";
        case ProgressiveGpuStreamingStatus::StagingCapExceeded:
            return "StagingCapExceeded";
        case ProgressiveGpuStreamingStatus::UploadTooLarge:
            return "UploadTooLarge";
        case ProgressiveGpuStreamingStatus::PendingLimitReached:
            return "PendingLimitReached";
        case ProgressiveGpuStreamingStatus::UnknownBatch: return "UnknownBatch";
        case ProgressiveGpuStreamingStatus::UploadFailed: return "UploadFailed";
        case ProgressiveGpuStreamingStatus::RetiredCapReached:
            return "RetiredCapReached";
        case ProgressiveGpuStreamingStatus::InvalidState: return "InvalidState";
    }
    return "Unknown";
}
