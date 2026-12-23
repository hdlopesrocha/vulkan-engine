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

    // Botanical trunk/age features (neutral defaults preserve legacy presets).
    float baseFlare = 0.0f;          // extra basal radius multiplier (root flare)
    float flareHeight = 0.18f;       // normalized height fraction of the flare
    float twist = 0.0f;              // 0..1 spiral twist along the trunk
    float crossSectionIrregularity = 0.0f; // 0..1 ribbing/irregular section
    int buttressCount = 0;           // radial buttress ribs at the base
    float deadBranchFraction = 0.0f; // fraction of outer branch candidates dead
    float brokenBranchFraction = 0.0f; // fraction of outer limbs broken to stubs
    float hollowFraction = 0.0f;     // 0..1 hollow trunk probability/size
    float cavityFraction = 0.0f;     // 0..1 trunk/branch cavity probability
    float knotTendency = 0.0f;       // 0..1 knot/burl capsules
    int clusteredStems = 1;          // pseudostem/sucker cluster (banana > 1)

    bool operator==(const TrunkProfile&) const = default;
};

} // namespace tree
