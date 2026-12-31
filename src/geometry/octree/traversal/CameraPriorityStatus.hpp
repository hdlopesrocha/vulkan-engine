#pragma once

#include <cstdint>

// Validation and evaluation status shared by camera snapshot construction and
// cell priority evaluation. Ok means a valid snapshot/result. Invalid results
// are deterministic lowest-priority values and carry one of the diagnostic
// reasons below.
enum class CameraPriorityStatus : std::uint8_t {
    Ok = 0,
    NonFiniteCamera,
    InvalidBasis,
    NonOrthogonalBasis,
    InvalidViewport,
    UnsupportedProjectionType,
    IdentityProjection,
    InvalidProjection,
    UnsupportedProjection,
    AspectMismatch,
    InvalidFov,
    InvalidClipPlanes,
    DegenerateFrustum,
    InvalidFocalScale,
    InvalidLodTarget,
    NonFiniteBounds,
    InvertedBounds,
    InvalidDetail,
    InvalidLodScale,
    InvalidReadiness,
    InvalidLayerId,
    InvalidWorkId,
    InvalidSnapshot,
    InvalidMorton
};

inline constexpr const char* cameraPriorityStatusName(
    CameraPriorityStatus status) {
    switch (status) {
        case CameraPriorityStatus::Ok: return "Ok";
        case CameraPriorityStatus::NonFiniteCamera: return "NonFiniteCamera";
        case CameraPriorityStatus::InvalidBasis: return "InvalidBasis";
        case CameraPriorityStatus::NonOrthogonalBasis:
            return "NonOrthogonalBasis";
        case CameraPriorityStatus::InvalidViewport: return "InvalidViewport";
        case CameraPriorityStatus::UnsupportedProjectionType:
            return "UnsupportedProjectionType";
        case CameraPriorityStatus::IdentityProjection:
            return "IdentityProjection";
        case CameraPriorityStatus::InvalidProjection:
            return "InvalidProjection";
        case CameraPriorityStatus::UnsupportedProjection:
            return "UnsupportedProjection";
        case CameraPriorityStatus::AspectMismatch: return "AspectMismatch";
        case CameraPriorityStatus::InvalidFov: return "InvalidFov";
        case CameraPriorityStatus::InvalidClipPlanes:
            return "InvalidClipPlanes";
        case CameraPriorityStatus::DegenerateFrustum:
            return "DegenerateFrustum";
        case CameraPriorityStatus::InvalidFocalScale:
            return "InvalidFocalScale";
        case CameraPriorityStatus::InvalidLodTarget:
            return "InvalidLodTarget";
        case CameraPriorityStatus::NonFiniteBounds: return "NonFiniteBounds";
        case CameraPriorityStatus::InvertedBounds: return "InvertedBounds";
        case CameraPriorityStatus::InvalidDetail: return "InvalidDetail";
        case CameraPriorityStatus::InvalidLodScale: return "InvalidLodScale";
        case CameraPriorityStatus::InvalidReadiness:
            return "InvalidReadiness";
        case CameraPriorityStatus::InvalidLayerId: return "InvalidLayerId";
        case CameraPriorityStatus::InvalidWorkId: return "InvalidWorkId";
        case CameraPriorityStatus::InvalidSnapshot: return "InvalidSnapshot";
        case CameraPriorityStatus::InvalidMorton: return "InvalidMorton";
    }
    return "Unknown";
}
