#pragma once

#include <cstddef>
#include <cstdint>

// Semantic surface substrate classes derived by Phase 11 surface formation
// from existing environmental, hydrological, erosion and climate fields.
// These are generation/debug hints; they do not replace the material renderer.
enum class SurfaceSubstrate : std::uint8_t {
    Bedrock = 0,
    Gravel,
    Sand,
    Alluvium,
    Loam,
    Organic,
    Count
};

inline constexpr std::size_t kSurfaceSubstrateCount =
    static_cast<std::size_t>(SurfaceSubstrate::Count);

inline const char* surfaceSubstrateName(SurfaceSubstrate substrate) {
    switch (substrate) {
        case SurfaceSubstrate::Bedrock: return "Bedrock";
        case SurfaceSubstrate::Gravel: return "Gravel";
        case SurfaceSubstrate::Sand: return "Sand";
        case SurfaceSubstrate::Alluvium: return "Alluvium";
        case SurfaceSubstrate::Loam: return "Loam";
        case SurfaceSubstrate::Organic: return "Organic";
        default: return "?";
    }
}
