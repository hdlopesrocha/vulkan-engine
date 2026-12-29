#pragma once

#include <cstdint>

enum class InvertebrateActivityPattern : std::uint8_t {
    Diurnal = 0,
    Nocturnal,
    Crepuscular,
    Cathemeral,
    Count
};

inline const char* invertebrateActivityPatternName(
    InvertebrateActivityPattern p) {
    switch (p) {
        case InvertebrateActivityPattern::Diurnal: return "Diurnal";
        case InvertebrateActivityPattern::Nocturnal: return "Nocturnal";
        case InvertebrateActivityPattern::Crepuscular: return "Crepuscular";
        case InvertebrateActivityPattern::Cathemeral: return "Cathemeral";
        default: return "?";
    }
}
