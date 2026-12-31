#pragma once

#include <cstdint>

enum class ProgressiveGpuUploadOperationKind : std::uint8_t {
    NodeFull = 0,
    NodeRange,
    RootFull,
    RootRange
};

inline constexpr const char* progressiveGpuUploadOperationKindName(
    ProgressiveGpuUploadOperationKind kind) {
    switch (kind) {
        case ProgressiveGpuUploadOperationKind::NodeFull: return "NodeFull";
        case ProgressiveGpuUploadOperationKind::NodeRange: return "NodeRange";
        case ProgressiveGpuUploadOperationKind::RootFull: return "RootFull";
        case ProgressiveGpuUploadOperationKind::RootRange: return "RootRange";
    }
    return "Unknown";
}
