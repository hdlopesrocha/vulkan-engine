#include "src/world/hydrology/HydrologyLakeClass.hpp"

const char* hydrologyLakeClassName(HydrologyLakeClass value) {
    switch (value) {
        case HydrologyLakeClass::Pond: return "Pond";
        case HydrologyLakeClass::Lake: return "Lake";
        case HydrologyLakeClass::ClosedBasin: return "Closed Basin";
        case HydrologyLakeClass::Count:
        default: return "Lake";
    }
}
