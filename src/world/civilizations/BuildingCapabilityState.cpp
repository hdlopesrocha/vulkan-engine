#include "src/world/civilizations/BuildingCapabilityState.hpp"

const char* buildingCapabilityStateName(BuildingCapabilityState state) {
    switch (state) {
        case BuildingCapabilityState::Supported: return "supported";
        case BuildingCapabilityState::Partial: return "partial";
        case BuildingCapabilityState::Unsupported: return "unsupported";
    }
    return "unsupported";
}
