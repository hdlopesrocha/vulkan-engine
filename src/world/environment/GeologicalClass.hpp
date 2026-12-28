#pragma once

#include <cstdint>

// Initial deterministic geological classification from terrain-derived
// properties. This is a semantic classification independent of the renderer's
// material/brush IDs; geologicalMaterialKey() is the stable mapping interface
// future material/vegetation systems can consume.
enum class GeologicalClass : std::uint8_t {
    Unknown = 0,
    ExposedRock = 1,
    Sedimentary = 2,
    Soil = 3,
    Sand = 4,
    Gravel = 5,
    AlluvialDeposit = 6,
    Count = 7
};

const char* geologicalClassName(GeologicalClass value);
const char* geologicalMaterialKey(GeologicalClass value);
