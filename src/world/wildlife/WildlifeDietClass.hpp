#pragma once

#include <cstdint>

enum class WildlifeDietClass : std::uint8_t {
    Herbivore = 0,
    Carnivore,
    Omnivore,
    Insectivore,
    Scavenger,
    Count
};

inline const char* wildlifeDietClassName(WildlifeDietClass d) {
    switch (d) {
        case WildlifeDietClass::Herbivore: return "Herbivore";
        case WildlifeDietClass::Carnivore: return "Carnivore";
        case WildlifeDietClass::Omnivore: return "Omnivore";
        case WildlifeDietClass::Insectivore: return "Insectivore";
        case WildlifeDietClass::Scavenger: return "Scavenger";
        default: return "?";
    }
}
