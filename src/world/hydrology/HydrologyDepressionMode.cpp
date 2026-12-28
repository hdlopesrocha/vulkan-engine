#include "src/world/hydrology/HydrologyDepressionMode.hpp"

#include <cstring>

const char* hydrologyDepressionModeName(HydrologyDepressionMode value) {
    switch (value) {
        case HydrologyDepressionMode::PreserveBasins:
            return "preserve-basins";
        case HydrologyDepressionMode::FillOnly:
            return "fill-only";
        case HydrologyDepressionMode::RawSinks:
            return "raw-sinks";
        case HydrologyDepressionMode::Count:
        default:
            return "preserve-basins";
    }
}

bool hydrologyDepressionModeFromName(const char* name,
                                     HydrologyDepressionMode& out) {
    if (name == nullptr) return false;
    if (std::strcmp(name, "preserve-basins") == 0 ||
        std::strcmp(name, "preserve") == 0) {
        out = HydrologyDepressionMode::PreserveBasins;
        return true;
    }
    if (std::strcmp(name, "fill-only") == 0 ||
        std::strcmp(name, "fill") == 0) {
        out = HydrologyDepressionMode::FillOnly;
        return true;
    }
    if (std::strcmp(name, "raw-sinks") == 0 ||
        std::strcmp(name, "raw") == 0) {
        out = HydrologyDepressionMode::RawSinks;
        return true;
    }
    return false;
}
