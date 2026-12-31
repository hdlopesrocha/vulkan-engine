#pragma once

#include <cstdint>

// Projection mode supported by a camera priority snapshot. The current engine
// camera builds right-handed Vulkan zero-to-one depth projection matrices
// (perspective in MyApp, with a Vulkan Y flip); orthographic is supported as
// an explicit validated snapshot mode for callers that supply a matching
// zero-to-one projection matrix.
enum class CameraProjectionType : std::uint8_t {
    Perspective = 0,
    Orthographic = 1
};

inline constexpr const char* cameraProjectionTypeName(
    CameraProjectionType type) {
    switch (type) {
        case CameraProjectionType::Perspective: return "Perspective";
        case CameraProjectionType::Orthographic: return "Orthographic";
    }
    return "Unknown";
}
