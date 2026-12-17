#pragma once

#include <cctype>
#include <cstdint>
#include <string_view>

// Per-material algorithm selector for Triplanar-mode surfaces (per-vertex
// TextureType::Triplanar). Explicit ProjectionX/Y/Z, Angular and Custom modes
// keep their own per-vertex semantics regardless of this choice.
//
// Each material carries its own mode (`MaterialProperties::surfaceMappingMode`);
// organic/natural scene materials default to SdfSurfaceFollowing and other
// materials default to Triplanar.
//
// The numbers are mirrored in shaders/includes/SurfaceMapping.glsl and in the
// Material::normalParams.w selector.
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

// Parse the CLI/env algorithm names (triplanar|sdf|spline and their aliases).
inline SurfaceMappingMode surfaceMappingModeFromName(std::string_view value) {
    char lower[32] = {};
    const size_t n = value.size() < sizeof(lower) - 1 ? value.size()
                                                       : sizeof(lower) - 1;
    for (size_t i = 0; i < n; ++i) {
        lower[i] = static_cast<char>(
            std::tolower(static_cast<unsigned char>(value[i])));
    }
    const std::string_view v(lower, n);
    if (v == "1" || v == "sdf" || v == "implicit" || v == "implicit-uvs" ||
        v == "sdf-surface-following")
        return SurfaceMappingMode::SdfSurfaceFollowing;
    if (v == "2" || v == "spline" || v == "splines" ||
        v == "smoothed-geodesic-splines")
        return SurfaceMappingMode::SmoothedGeodesicSplines;
    return SurfaceMappingMode::Triplanar;
}

inline constexpr uint32_t surfaceMappingModeBit(SurfaceMappingMode mode) {
    return 1u << static_cast<uint32_t>(mode);
}
