#pragma once

#include <cstdint>

// Height transformation applied to the scalar extracted from Albedo before the
// bump/carving height field is generated. The ids are uploaded in the packed
// Material record and decoded by VideoRenderer.frag; keep them in sync with the
// BUMP_TRANSFORM_* constants there. Contrast is also an independent stage for
// every transform (the Contrast selection is a pass-through, so the shared
// contrast multiplier is applied exactly once).
enum class VideoBumpTransform : uint32_t {
    Linear = 0,
    Power,
    Smoothstep,
    Threshold,
    Levels,
    Contrast,
    Count,
};

inline const char* videoBumpTransformName(VideoBumpTransform transform) {
    switch (transform) {
        case VideoBumpTransform::Power: return "Power";
        case VideoBumpTransform::Smoothstep: return "Smoothstep";
        case VideoBumpTransform::Threshold: return "Threshold";
        case VideoBumpTransform::Levels: return "Levels";
        case VideoBumpTransform::Contrast: return "Contrast";
        default: return "Linear";
    }
}
