#pragma once

namespace tree {

// Root system architecture archetype used by the generator and validation
// catalogue.
enum class RootArchitecture {
    Taproot = 0,
    Heart,
    Lateral,
    Surface,
    Buttress,
    Fibrous,
    Count
};

inline const char* rootArchitectureName(RootArchitecture architecture) {
    switch (architecture) {
        case RootArchitecture::Taproot:  return "Taproot";
        case RootArchitecture::Heart:    return "Heart roots";
        case RootArchitecture::Lateral:  return "Lateral spreading";
        case RootArchitecture::Surface:  return "Surface / exposed";
        case RootArchitecture::Buttress: return "Buttress / plate";
        case RootArchitecture::Fibrous:  return "Fibrous";
        default:                         return "?";
    }
}

} // namespace tree
