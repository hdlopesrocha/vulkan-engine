#include "src/world/environment/GeologicalFormationClass.hpp"

const char* geologicalFormationClassName(GeologicalFormationClass value) {
    switch (value) {
        case GeologicalFormationClass::Lowland: return "Lowland";
        case GeologicalFormationClass::Basin: return "Basin";
        case GeologicalFormationClass::MountainRange: return "Mountain range";
        case GeologicalFormationClass::RidgeBelt: return "Ridge belt";
        case GeologicalFormationClass::Escarpment: return "Escarpment";
        case GeologicalFormationClass::Valley: return "Valley";
        case GeologicalFormationClass::StrataBench: return "Strata bench";
        case GeologicalFormationClass::Count:
        case GeologicalFormationClass::Unknown:
        default: return "Unknown";
    }
}
