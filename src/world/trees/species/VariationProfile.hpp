#pragma once

namespace tree {

// Deterministic per-instance variation controls. The seed selects the
// individual; variation strengths apply bounded deterministic offsets to crown
// shape, branch geometry and foliage placement without mutating the species.
struct VariationProfile {
    int seed = 42;
    float individualVariation = 0.0f;
    float crownVariation = 0.0f;
    float branchVariation = 0.0f;
    float foliageVariation = 0.0f;

    bool operator==(const VariationProfile&) const = default;
};

} // namespace tree
