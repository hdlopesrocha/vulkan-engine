#pragma once

#include <cstdint>

// Explicit lifecycle state of a registered work item. `Deferred` is reported
// for a valid queued item that survived at least one completed frame without
// being selected; internally it remains queued and eligible. Selected means
// dispatched/executing and awaits completeWork(), cancelWork() or resumeWork().
enum class WorkState : std::uint8_t {
    Pending = 0,
    Ready = 1,
    Deferred = 2,
    Selected = 3,
    Completed = 4,
    Cancelled = 5,
    Invalid = 6
};

inline constexpr const char* workStateName(WorkState state) {
    switch (state) {
        case WorkState::Pending: return "Pending";
        case WorkState::Ready: return "Ready";
        case WorkState::Deferred: return "Deferred";
        case WorkState::Selected: return "Selected";
        case WorkState::Completed: return "Completed";
        case WorkState::Cancelled: return "Cancelled";
        case WorkState::Invalid: return "Invalid";
    }
    return "Unknown";
}
