#include "src/world/hydrology/HydrologyFlowDirection.hpp"

const char* hydrologyFlowDirectionName(HydrologyFlowDirection value) {
    switch (value) {
        case HydrologyFlowDirection::East: return "E";
        case HydrologyFlowDirection::SouthEast: return "SE";
        case HydrologyFlowDirection::South: return "S";
        case HydrologyFlowDirection::SouthWest: return "SW";
        case HydrologyFlowDirection::West: return "W";
        case HydrologyFlowDirection::NorthWest: return "NW";
        case HydrologyFlowDirection::North: return "N";
        case HydrologyFlowDirection::NorthEast: return "NE";
        case HydrologyFlowDirection::Outlet: return "Outlet";
        default: return "Outlet";
    }
}

glm::ivec2 hydrologyFlowDirectionOffset(HydrologyFlowDirection value) {
    switch (value) {
        case HydrologyFlowDirection::East: return {1, 0};
        case HydrologyFlowDirection::SouthEast: return {1, 1};
        case HydrologyFlowDirection::South: return {0, 1};
        case HydrologyFlowDirection::SouthWest: return {-1, 1};
        case HydrologyFlowDirection::West: return {-1, 0};
        case HydrologyFlowDirection::NorthWest: return {-1, -1};
        case HydrologyFlowDirection::North: return {0, -1};
        case HydrologyFlowDirection::NorthEast: return {1, -1};
        case HydrologyFlowDirection::Outlet:
        default: return {0, 0};
    }
}
