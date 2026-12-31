#pragma once

#include <cstdint>

// Deterministic operation/frame status for the hierarchical work scheduler.
enum class SchedulerStatus : std::uint8_t {
    Ok = 0,
    DuplicateWork,
    UnknownWork,
    StaleGeneration,
    InvalidState,
    InvalidIdentity,
    InvalidParent,
    InvalidWorkClass,
    InvalidCost,
    InvalidArgument,
    InvalidConfiguration,
    InvalidSnapshot
};

inline constexpr const char* schedulerStatusName(SchedulerStatus status) {
    switch (status) {
        case SchedulerStatus::Ok: return "Ok";
        case SchedulerStatus::DuplicateWork: return "DuplicateWork";
        case SchedulerStatus::UnknownWork: return "UnknownWork";
        case SchedulerStatus::StaleGeneration: return "StaleGeneration";
        case SchedulerStatus::InvalidState: return "InvalidState";
        case SchedulerStatus::InvalidIdentity: return "InvalidIdentity";
        case SchedulerStatus::InvalidParent: return "InvalidParent";
        case SchedulerStatus::InvalidWorkClass: return "InvalidWorkClass";
        case SchedulerStatus::InvalidCost: return "InvalidCost";
        case SchedulerStatus::InvalidArgument: return "InvalidArgument";
        case SchedulerStatus::InvalidConfiguration:
            return "InvalidConfiguration";
        case SchedulerStatus::InvalidSnapshot: return "InvalidSnapshot";
    }
    return "Unknown";
}
