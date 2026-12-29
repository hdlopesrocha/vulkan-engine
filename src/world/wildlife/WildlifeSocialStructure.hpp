#pragma once

#include <cstdint>

enum class WildlifeSocialStructure : std::uint8_t {
    Solitary = 0,
    Pair,
    Herd,
    Flock,
    Pack,
    Colony,
    Count
};

inline const char* wildlifeSocialStructureName(WildlifeSocialStructure s) {
    switch (s) {
        case WildlifeSocialStructure::Solitary: return "Solitary";
        case WildlifeSocialStructure::Pair: return "Pair";
        case WildlifeSocialStructure::Herd: return "Herd";
        case WildlifeSocialStructure::Flock: return "Flock";
        case WildlifeSocialStructure::Pack: return "Pack";
        case WildlifeSocialStructure::Colony: return "Colony";
        default: return "?";
    }
}
