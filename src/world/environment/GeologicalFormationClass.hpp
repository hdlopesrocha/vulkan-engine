#pragma once

#include <cstdint>

// Semantic formation class derived from the deterministic geological formation
// model. This is terrain/geology data, not a material or brush identifier.
enum class GeologicalFormationClass : std::uint8_t {
    Unknown = 0,
    Lowland = 1,
    Basin = 2,
    MountainRange = 3,
    RidgeBelt = 4,
    Escarpment = 5,
    Valley = 6,
    StrataBench = 7,
    Count = 8
};

const char* geologicalFormationClassName(GeologicalFormationClass value);
