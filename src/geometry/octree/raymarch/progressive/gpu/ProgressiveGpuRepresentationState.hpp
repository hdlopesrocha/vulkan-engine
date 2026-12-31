#pragma once

#include <cstdint>

enum class ProgressiveGpuRepresentationState : std::uint8_t {
    Empty = 0,
    Uploading,
    UploadComplete,
    Published,
    Retired,
    Failed,
    Cancelled
};

inline constexpr const char* progressiveGpuRepresentationStateName(
    ProgressiveGpuRepresentationState state) {
    switch (state) {
        case ProgressiveGpuRepresentationState::Empty: return "Empty";
        case ProgressiveGpuRepresentationState::Uploading: return "Uploading";
        case ProgressiveGpuRepresentationState::UploadComplete:
            return "UploadComplete";
        case ProgressiveGpuRepresentationState::Published: return "Published";
        case ProgressiveGpuRepresentationState::Retired: return "Retired";
        case ProgressiveGpuRepresentationState::Failed: return "Failed";
        case ProgressiveGpuRepresentationState::Cancelled: return "Cancelled";
    }
    return "Unknown";
}
