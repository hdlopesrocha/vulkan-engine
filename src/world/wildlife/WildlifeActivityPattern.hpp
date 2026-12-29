#pragma once

#include <cstdint>

enum class WildlifeActivityPattern : std::uint8_t {
    Diurnal = 0,
    Nocturnal,
    Crepuscular,
    Cathemeral,
    Count
};

inline const char* wildlifeActivityPatternName(WildlifeActivityPattern p) {
    switch (p) {
        case WildlifeActivityPattern::Diurnal: return "Diurnal";
        case WildlifeActivityPattern::Nocturnal: return "Nocturnal";
        case WildlifeActivityPattern::Crepuscular: return "Crepuscular";
        case WildlifeActivityPattern::Cathemeral: return "Cathemeral";
        default: return "?";
    }
}
