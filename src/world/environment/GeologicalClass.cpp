#include "src/world/environment/GeologicalClass.hpp"

const char* geologicalClassName(GeologicalClass value) {
    switch (value) {
        case GeologicalClass::ExposedRock: return "Exposed rock";
        case GeologicalClass::Sedimentary: return "Sedimentary terrain";
        case GeologicalClass::Soil: return "Soil";
        case GeologicalClass::Sand: return "Sand";
        case GeologicalClass::Gravel: return "Gravel";
        case GeologicalClass::AlluvialDeposit: return "Alluvial deposit";
        case GeologicalClass::Count:
        case GeologicalClass::Unknown:
        default: return "Unknown";
    }
}

const char* geologicalMaterialKey(GeologicalClass value) {
    switch (value) {
        case GeologicalClass::ExposedRock: return "rock.exposed";
        case GeologicalClass::Sedimentary: return "rock.sedimentary";
        case GeologicalClass::Soil: return "soil";
        case GeologicalClass::Sand: return "sand";
        case GeologicalClass::Gravel: return "gravel";
        case GeologicalClass::AlluvialDeposit: return "alluvium";
        case GeologicalClass::Count:
        case GeologicalClass::Unknown:
        default: return "unknown";
    }
}
