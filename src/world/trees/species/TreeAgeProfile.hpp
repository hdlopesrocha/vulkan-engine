#pragma once

namespace tree {

// Scalar morphology overrides for one age stage. Existing multiplicative fields
// shape overall generation; the botanical fields after them drive non-scalar
// age progression (flare, bark, roots, deadwood, cavities, irregularity,
// reproductive maturity). Defaults are neutral so older data remains valid.
struct TreeAgeProfile {
    float overallScale = 1.0f;
    float trunkHeightScale = 1.0f;
    float trunkRadiusScale = 1.0f;
    float crownCenterScale = 1.0f;
    float crownWidthScale = 1.0f;
    float crownHeightScale = 1.0f;
    float crownDepthScale = 1.0f;
    float branchLengthScale = 1.0f;
    float branchAngleScale = 1.0f;
    float growthIterationScale = 1.0f;
    float attractorCountScale = 1.0f;
    float foliageDensityScale = 1.0f;
    float foliageSizeScale = 1.0f;
    float gravityScale = 1.0f;
    float apicalDominanceScale = 1.0f;
    int maxBranchOrderDelta = 0;

    // Botanical progression fields.
    float trunkFlareScale = 1.0f;
    float barkRugosityScale = 1.0f;
    float rootExposureScale = 1.0f;
    float rootSpreadScale = 1.0f;
    float rootDepthScale = 1.0f;
    float deadBranchScale = 1.0f;
    float brokenBranchScale = 1.0f;
    float hollowScale = 1.0f;
    float cavityScale = 1.0f;
    float crownIrregularityScale = 1.0f;
    float featureScale = 1.0f;
    float branchTwistScale = 1.0f;
    float foliageAgeShift = 0.0f;

    bool operator==(const TreeAgeProfile&) const = default;
};

// Linear interpolation of every scalar field between two stages.
TreeAgeProfile interpolateTreeAgeProfile(const TreeAgeProfile& a,
                                         const TreeAgeProfile& b, float t);

} // namespace tree
