#pragma once

namespace tree {

// Branch topology, angle, curvature and lateral-branch controls. Defaults are
// neutral legacy values so existing paper/cork presets keep their exact
// space-colonization output.
struct BranchingProfile {
    int maxBranchOrder = 0;          // 0 = unlimited legacy behaviour
    float branchingFrequency = 1.0f; // lateral bud activation probability (0..1)
    float branchAngleDeg = 45.0f;    // target lateral divergence
    float branchAngleVariationDeg = 0.0f;
    float branchCurvature = 0.0f;    // deterministic per-segment bend
    float branchLengthScale = 1.0f;
    float branchLengthVariation = 0.0f;
    float apicalDominance = 0.0f;    // 0 = neutral legacy; 1 = strong leader bias
    float lateralBranching = 1.0f;   // scales lateral branch drive/length
    float orderDistributionBias = 0.0f; // shifts branch order distribution
    float splitProbability = 0.0f;   // deterministic split buds

    bool operator==(const BranchingProfile&) const = default;
};

} // namespace tree
