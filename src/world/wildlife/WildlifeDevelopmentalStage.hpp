#pragma once

#include <cstdint>

enum class WildlifeDevelopmentalStage : std::uint8_t {
    Juvenile = 0,
    Subadult,
    Adult,
    Senior,
    Count
};

inline const char* wildlifeDevelopmentalStageName(
    WildlifeDevelopmentalStage s) {
    switch (s) {
        case WildlifeDevelopmentalStage::Juvenile: return "Juvenile";
        case WildlifeDevelopmentalStage::Subadult: return "Subadult";
        case WildlifeDevelopmentalStage::Adult: return "Adult";
        case WildlifeDevelopmentalStage::Senior: return "Senior";
        default: return "?";
    }
}
