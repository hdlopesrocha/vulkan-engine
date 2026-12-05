#pragma once

namespace tree {

// Where inside the crown the attraction points live. `Shell` reproduces the
// paper's "attraction points near the envelope" examples (Fig. 7).
enum class AttractorDistribution {
    Volume = 0,
    Shell,
    Count
};

inline const char* attractorDistributionName(AttractorDistribution distribution) {
    switch (distribution) {
        case AttractorDistribution::Volume: return "Volume";
        case AttractorDistribution::Shell:  return "Shell (near envelope)";
        default:                            return "?";
    }
}

} // namespace tree
