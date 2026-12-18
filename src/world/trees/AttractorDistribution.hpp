#pragma once

namespace tree {

// Where inside the crown the attraction points live and how they are sampled.
// Volume and Shell preserve the original Runions et al. modes (Figure 7 shell
// uses crownShellThickness); the remaining modes are opt-in extensions.
enum class AttractorDistribution {
    Volume = 0,
    Shell,
    BlueNoise,
    UniformRandom,
    Stratified,
    Perlin,
    Fbm,
    Clustered,
    Hybrid,
    Count
};

inline const char* attractorDistributionName(AttractorDistribution distribution) {
    switch (distribution) {
        case AttractorDistribution::Volume:        return "Uniform volume";
        case AttractorDistribution::Shell:         return "Shell (near envelope)";
        case AttractorDistribution::BlueNoise:     return "Blue noise (Poisson disk)";
        case AttractorDistribution::UniformRandom: return "Uniform random";
        case AttractorDistribution::Stratified:    return "Stratified";
        case AttractorDistribution::Perlin:        return "Perlin density";
        case AttractorDistribution::Fbm:           return "fBm density";
        case AttractorDistribution::Clustered:     return "Clustered";
        case AttractorDistribution::Hybrid:        return "Hybrid";
        default:                                    return "?";
    }
}

} // namespace tree
