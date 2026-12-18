#pragma once

namespace tree {

// CPU procedural noise modes shared by attractor displacement and density
// modulation. None disables a stage; Perlin/Fbm use the existing CPU gradient
// Perlin mirror; Directional uses a periodic directional wave.
enum class TreeNoiseType {
    None = 0,
    Perlin,
    Fbm,
    Directional,
    Count
};

inline const char* treeNoiseTypeName(TreeNoiseType type) {
    switch (type) {
        case TreeNoiseType::None:        return "None";
        case TreeNoiseType::Perlin:      return "Perlin";
        case TreeNoiseType::Fbm:         return "fBm";
        case TreeNoiseType::Directional: return "Directional";
        default:                         return "?";
    }
}

} // namespace tree
