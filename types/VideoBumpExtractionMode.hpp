#pragma once

#include <cstdint>

// Scalar information extracted from the video Albedo frame for the
// albedo-derived bump/carving height field. The ids are uploaded in the packed
// Material record and decoded by VideoRenderer.frag; keep them in sync with the
// BUMP_EXTRACT_* constants there.
enum class VideoBumpExtractionMode : uint32_t {
    Luminance = 0,
    Red,
    Green,
    Blue,
    MaximumRgb,
    MinimumRgb,
    Saturation,
    Count,
};

inline const char* videoBumpExtractionModeName(VideoBumpExtractionMode mode) {
    switch (mode) {
        case VideoBumpExtractionMode::Red: return "Red";
        case VideoBumpExtractionMode::Green: return "Green";
        case VideoBumpExtractionMode::Blue: return "Blue";
        case VideoBumpExtractionMode::MaximumRgb: return "Maximum RGB";
        case VideoBumpExtractionMode::MinimumRgb: return "Minimum RGB";
        case VideoBumpExtractionMode::Saturation: return "Saturation";
        default: return "Luminance";
    }
}
