#pragma once

namespace tree {

// Species configuration for the pre-grown trunk and primary stem shape.
struct TrunkProfile {
    float initialHeight = 0.0f;      // 0 = legacy auto height from crown dimensions
    float initialRadius = 0.045f;    // maps to TreeParameters::rootRadius
    float taper = 0.965f;            // maps to TreeParameters::taper
    float curvature = 0.10f;         // trunk lean/wobble amplitude
    float asymmetry = 0.0f;          // persistent lateral lean
    float branchingHeight = 0.0f;    // 0 = derive from crown bottom
    float irregularity = 1.0f;       // wobble frequency/amplitude variation

    bool operator==(const TrunkProfile&) const = default;
};

} // namespace tree
