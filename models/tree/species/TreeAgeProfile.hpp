#pragma once

namespace tree {

// Scalar morphology overrides for one age stage. Values multiply or offset
// the base species profile before generation; interpolation between stages is
// linear in this multiplier space.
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

    bool operator==(const TreeAgeProfile&) const = default;
};

// Linear interpolation of every scalar field between two stages.
TreeAgeProfile interpolateTreeAgeProfile(const TreeAgeProfile& a,
                                         const TreeAgeProfile& b, float t);

} // namespace tree
