#pragma once

#include <cstdint>

#include "src/world/environment/GeologicalClass.hpp"
#include "src/world/geotime/GeologicalRockType.hpp"

// Data-driven geological material properties. Values are normalized
// procedural proxies [0,1] (except relativeAgeRank) intended for weathering,
// erosion resistance, drainage/soil and vegetation suitability; they are not
// calibrated engineering measurements. Material appearance is mapped through
// materialClass/geologicalMaterialKey to the existing procedural material
// library, never duplicated here.
struct GeologicalRockProperties {
    GeologicalRockType rockType = GeologicalRockType::Granite;
    // Relative geological age rank: 0 oldest, larger values younger.
    std::uint8_t relativeAgeRank = 0u;
    float rockStrength = 0.85f;           // resistance to fracture/erosion
    float porosity = 0.03f;               // void fraction proxy
    float permeability = 0.08f;           // water transmission proxy
    float weatheringSusceptibility = 0.35f;
    float fractureDensity = 0.5f;         // existing fracture proxy
    float sedimentCharacter = 0.05f;      // 0 coherent bedrock .. 1 loose
    float erosionResistance = 0.82f;      // used by erosion/provider paths
    float waterRetention = 0.2f;          // soil/rock moisture retention proxy
    float drainage = 0.75f;               // free-draining proxy
    GeologicalClass materialClass = GeologicalClass::ExposedRock;
};
