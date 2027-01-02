#pragma once

#include <cstdint>

// Analytic diagnostic/test terrain families used by the Task 05 terrain
// validation scene and CPU tests. These are ordinary height functions, not a
// second production terrain generator.
enum class WildlifeTerrainShape : std::uint8_t {
    Flat = 0,
    Uphill = 1,
    Downhill = 2,
    CrossSlope = 3,
    Uneven = 4,
    Step = 5,
};

inline const char* wildlifeTerrainShapeName(WildlifeTerrainShape shape) {
    switch (shape) {
        case WildlifeTerrainShape::Flat: return "flat";
        case WildlifeTerrainShape::Uphill: return "uphill";
        case WildlifeTerrainShape::Downhill: return "downhill";
        case WildlifeTerrainShape::CrossSlope: return "cross_slope";
        case WildlifeTerrainShape::Uneven: return "uneven";
        case WildlifeTerrainShape::Step: return "step";
    }
    return "unknown";
}
