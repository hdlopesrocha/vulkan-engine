#include "src/world/trees/species/TreeAgeProfile.hpp"

#include <algorithm>
#include <cmath>

namespace tree {
namespace {

float lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

} // namespace

TreeAgeProfile interpolateTreeAgeProfile(const TreeAgeProfile& a,
                                         const TreeAgeProfile& b, float t) {
    const float u = std::clamp(t, 0.0f, 1.0f);
    TreeAgeProfile r;
    r.overallScale = lerp(a.overallScale, b.overallScale, u);
    r.trunkHeightScale = lerp(a.trunkHeightScale, b.trunkHeightScale, u);
    r.trunkRadiusScale = lerp(a.trunkRadiusScale, b.trunkRadiusScale, u);
    r.crownCenterScale = lerp(a.crownCenterScale, b.crownCenterScale, u);
    r.crownWidthScale = lerp(a.crownWidthScale, b.crownWidthScale, u);
    r.crownHeightScale = lerp(a.crownHeightScale, b.crownHeightScale, u);
    r.crownDepthScale = lerp(a.crownDepthScale, b.crownDepthScale, u);
    r.branchLengthScale = lerp(a.branchLengthScale, b.branchLengthScale, u);
    r.branchAngleScale = lerp(a.branchAngleScale, b.branchAngleScale, u);
    r.growthIterationScale = lerp(a.growthIterationScale, b.growthIterationScale, u);
    r.attractorCountScale = lerp(a.attractorCountScale, b.attractorCountScale, u);
    r.foliageDensityScale = lerp(a.foliageDensityScale, b.foliageDensityScale, u);
    r.foliageSizeScale = lerp(a.foliageSizeScale, b.foliageSizeScale, u);
    r.gravityScale = lerp(a.gravityScale, b.gravityScale, u);
    r.apicalDominanceScale = lerp(a.apicalDominanceScale, b.apicalDominanceScale, u);
    r.maxBranchOrderDelta = static_cast<int>(
        std::lround(lerp(static_cast<float>(a.maxBranchOrderDelta),
                         static_cast<float>(b.maxBranchOrderDelta), u)));
    return r;
}

} // namespace tree
