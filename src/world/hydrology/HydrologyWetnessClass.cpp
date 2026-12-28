#include "src/world/hydrology/HydrologyWetnessClass.hpp"

const char* hydrologyWetnessClassName(HydrologyWetnessClass value) {
    switch (value) {
        case HydrologyWetnessClass::Dry: return "Dry";
        case HydrologyWetnessClass::MoistRiparian: return "Moist Riparian";
        case HydrologyWetnessClass::FloodProne: return "Flood Prone";
        case HydrologyWetnessClass::Wetland: return "Wetland";
        case HydrologyWetnessClass::OpenWater: return "Open Water";
        case HydrologyWetnessClass::Count:
        default: return "Dry";
    }
}
