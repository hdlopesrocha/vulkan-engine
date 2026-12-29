#pragma once

#include <cstdint>

enum class WildlifeActivity : std::uint8_t {
    Idle = 0,
    Moving,
    Feeding,
    Resting,
    Fleeing,
    Social,
    Reproduction,
    Migration,
    Count
};

inline const char* wildlifeActivityName(WildlifeActivity a) {
    switch (a) {
        case WildlifeActivity::Idle: return "Idle";
        case WildlifeActivity::Moving: return "Moving";
        case WildlifeActivity::Feeding: return "Feeding";
        case WildlifeActivity::Resting: return "Resting";
        case WildlifeActivity::Fleeing: return "Fleeing";
        case WildlifeActivity::Social: return "Social";
        case WildlifeActivity::Reproduction: return "Reproduction";
        case WildlifeActivity::Migration: return "Migration";
        default: return "?";
    }
}
