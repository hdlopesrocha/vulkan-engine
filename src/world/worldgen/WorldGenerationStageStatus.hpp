#pragma once

#include <cstdint>

// Per-stage manifest status. Skipped covers disabled stages, Reused covers
// outputs retained from a previous compatible generation and Completed covers
// stages generated in this pass.
enum class WorldGenerationStageStatus : std::uint8_t {
    Pending = 0,
    Running,
    Completed,
    Reused,
    Skipped,
    Failed,
    Cancelled
};

inline const char* worldGenerationStageStatusName(
    WorldGenerationStageStatus status) {
    switch (status) {
        case WorldGenerationStageStatus::Pending: return "Pending";
        case WorldGenerationStageStatus::Running: return "Running";
        case WorldGenerationStageStatus::Completed: return "Completed";
        case WorldGenerationStageStatus::Reused: return "Reused";
        case WorldGenerationStageStatus::Skipped: return "Skipped";
        case WorldGenerationStageStatus::Failed: return "Failed";
        case WorldGenerationStageStatus::Cancelled: return "Cancelled";
        default: return "?";
    }
}
