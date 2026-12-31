#pragma once

#include <cstdint>

enum class ProgressiveResidencyWorkPhase : std::uint8_t {
    Registered = 0,
    Scheduled,
    AwaitingPageIn,
    DeferredBudget,
    DeferredCapture,
    Capturing,
    Captured,
    Completed,
    Cancelled,
    TerminalFailed
};

inline constexpr const char* progressiveResidencyWorkPhaseName(
    ProgressiveResidencyWorkPhase phase) {
    switch (phase) {
        case ProgressiveResidencyWorkPhase::Registered: return "Registered";
        case ProgressiveResidencyWorkPhase::Scheduled: return "Scheduled";
        case ProgressiveResidencyWorkPhase::AwaitingPageIn:
            return "AwaitingPageIn";
        case ProgressiveResidencyWorkPhase::DeferredBudget:
            return "DeferredBudget";
        case ProgressiveResidencyWorkPhase::DeferredCapture:
            return "DeferredCapture";
        case ProgressiveResidencyWorkPhase::Capturing: return "Capturing";
        case ProgressiveResidencyWorkPhase::Captured: return "Captured";
        case ProgressiveResidencyWorkPhase::Completed: return "Completed";
        case ProgressiveResidencyWorkPhase::Cancelled: return "Cancelled";
        case ProgressiveResidencyWorkPhase::TerminalFailed:
            return "TerminalFailed";
    }
    return "Unknown";
}
