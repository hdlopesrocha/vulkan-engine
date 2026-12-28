#include "src/world/environment/SoilClass.hpp"

const char* soilClassName(SoilClass value) {
    switch (value) {
        case SoilClass::Bedrock: return "Bedrock";
        case SoilClass::ThinSoil: return "Thin soil";
        case SoilClass::Sandy: return "Sandy";
        case SoilClass::Gravelly: return "Gravelly";
        case SoilClass::Alluvial: return "Alluvial";
        case SoilClass::Loam: return "Loam";
        case SoilClass::Count:
        default: return "Unknown";
    }
}

const char* soilMaterialKey(SoilClass value) {
    switch (value) {
        case SoilClass::Bedrock: return "bedrock";
        case SoilClass::ThinSoil: return "soil.thin";
        case SoilClass::Sandy: return "sand";
        case SoilClass::Gravelly: return "gravel";
        case SoilClass::Alluvial: return "alluvium";
        case SoilClass::Loam: return "loam";
        case SoilClass::Count:
        default: return "unknown";
    }
}
