#pragma once

namespace tree {

// Species bark surface archetype. Controls only data-driven SDF/material
// parameters and exported metadata; no procedural material library changes.
enum class BarkType {
    Smooth = 0,
    Fissured,
    Cork,
    Peeling,
    ScalyPlates,
    Twisted,
    Fibrous,
    Count
};

inline const char* barkTypeName(BarkType type) {
    switch (type) {
        case BarkType::Smooth:      return "Smooth";
        case BarkType::Fissured:    return "Fissured";
        case BarkType::Cork:        return "Cork (thick spongy)";
        case BarkType::Peeling:     return "Peeling / exfoliating";
        case BarkType::ScalyPlates: return "Scaly plates";
        case BarkType::Twisted:     return "Twisted folds";
        case BarkType::Fibrous:     return "Fibrous strips";
        default:                    return "?";
    }
}

} // namespace tree
