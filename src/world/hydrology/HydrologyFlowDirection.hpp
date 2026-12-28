#pragma once

#include <cstdint>

#include <glm/glm.hpp>

// D8 neighbour direction codes in deterministic scan order: E, SE, S, SW,
// W, NW, N, NE in world X/Z (x east, z south/increasing row), plus Outlet for
// map-boundary/terminal sink cells. The dominant direction is also used as the
// downstream link for river/watershed connectivity under MFD accumulation.
enum class HydrologyFlowDirection : std::uint8_t {
    East = 0,
    SouthEast = 1,
    South = 2,
    SouthWest = 3,
    West = 4,
    NorthWest = 5,
    North = 6,
    NorthEast = 7,
    Outlet = 8
};

const char* hydrologyFlowDirectionName(HydrologyFlowDirection value);
glm::ivec2 hydrologyFlowDirectionOffset(HydrologyFlowDirection value);
