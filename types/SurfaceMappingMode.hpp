#pragma once

#include <cstdint>

// Algorithm selector for Triplanar-mode surfaces (per-vertex
// TextureType::Triplanar). Explicit ProjectionX/Y/Z, Angular and Custom modes
// keep their own per-vertex semantics regardless of this choice.
//
// Each material carries its own mode (`MaterialProperties::surfaceMappingMode`);
// `Settings::surfaceMappingMode` is the default for materials that inherit the
// global setting. Organic/natural materials override it with
// SdfSurfaceFollowing.
//
// The numbers are mirrored in shaders/includes/SurfaceMapping.glsl and in the
// Material::normalParams.w selector / UniformObject::mappingFlags.x.
enum class SurfaceMappingMode : uint32_t {
    Triplanar = 0,
    SdfSurfaceFollowing = 1,
    SmoothedGeodesicSplines = 2,
};

inline constexpr const char* kSurfaceMappingModeNames[] = {
    "Triplanar",
    "SDF Surface-Following",
    "Smoothed Geodesic Splines",
};

inline constexpr uint32_t kSurfaceMappingModeCount = 3u;

inline const char* surfaceMappingModeName(SurfaceMappingMode mode) {
    const uint32_t index = static_cast<uint32_t>(mode);
    return index < kSurfaceMappingModeCount ? kSurfaceMappingModeNames[index]
                                            : kSurfaceMappingModeNames[0];
}

inline SurfaceMappingMode surfaceMappingModeFromInt(int value) {
    if (value <= 0 || value >= static_cast<int>(kSurfaceMappingModeCount))
        return SurfaceMappingMode::Triplanar;
    return static_cast<SurfaceMappingMode>(value);
}

// Resolve the effective mode for one material. A non-Triplanar per-material
// value is an explicit override; a Triplanar material follows the global
// Settings::surfaceMappingMode when `useGlobal` is true and stays Triplanar
// when the override is disabled.
inline SurfaceMappingMode effectiveSurfaceMappingMode(
    SurfaceMappingMode materialMode, bool useGlobal,
    SurfaceMappingMode globalMode) {
    if (materialMode != SurfaceMappingMode::Triplanar) return materialMode;
    return useGlobal ? globalMode : SurfaceMappingMode::Triplanar;
}

inline constexpr uint32_t surfaceMappingModeBit(SurfaceMappingMode mode) {
    return 1u << static_cast<uint32_t>(mode);
}
