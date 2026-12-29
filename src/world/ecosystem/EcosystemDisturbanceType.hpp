#pragma once

#include <cstdint>

// Lightweight deterministic disturbance types. Fire is an optional,
// future-extensible mortality mode only: no ignition/spread/fuel simulation is
// implemented in Phase 10.
enum class EcosystemDisturbanceType : std::uint8_t {
    None = 0,
    Mortality,
    Windthrow,
    Drought,
    Fire,
    Count
};

inline const char* ecosystemDisturbanceTypeName(
    EcosystemDisturbanceType type) {
    switch (type) {
        case EcosystemDisturbanceType::None: return "None";
        case EcosystemDisturbanceType::Mortality: return "Mortality";
        case EcosystemDisturbanceType::Windthrow: return "Windthrow";
        case EcosystemDisturbanceType::Drought: return "Drought";
        case EcosystemDisturbanceType::Fire: return "Fire (optional)";
        default: return "?";
    }
}
