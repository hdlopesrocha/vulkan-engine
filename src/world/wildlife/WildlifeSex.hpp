#pragma once

#include <cstdint>

enum class WildlifeSex : std::uint8_t {
    Unknown = 0,
    Female,
    Male,
    Count
};

inline const char* wildlifeSexName(WildlifeSex s) {
    switch (s) {
        case WildlifeSex::Female: return "Female";
        case WildlifeSex::Male: return "Male";
        case WildlifeSex::Unknown: return "Unknown";
        default: return "?";
    }
}
