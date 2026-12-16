#pragma once

#include <cstdint>

// Quality tiers for the universal procedural SDF material system. Presets
// filter sub-pixel shading micro-detail and pebble neighbourhood work while
// retaining actual SDF geometry and world-anchored repetition positions.
enum class ProceduralSdfQuality : uint32_t {
    Performance = 0,
    Balanced = 1,
    HighQuality = 2,
    UltraQuality = 3,
    Count,
};

inline constexpr uint32_t kProceduralSdfQualityCount =
    static_cast<uint32_t>(ProceduralSdfQuality::Count);

inline const char* proceduralSdfQualityName(ProceduralSdfQuality quality) {
    switch (quality) {
        case ProceduralSdfQuality::Performance: return "Performance";
        case ProceduralSdfQuality::Balanced: return "Balanced";
        case ProceduralSdfQuality::HighQuality: return "High Quality";
        case ProceduralSdfQuality::UltraQuality: return "Ultra Quality";
        default: return "Unknown";
    }
}
