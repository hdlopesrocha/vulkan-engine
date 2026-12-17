#pragma once
#include <glm/glm.hpp>
#include <array>
#include <cstdint>

inline constexpr std::array<glm::ivec3, 8> CUBE_CORNERS = {{
    {0, 0, 0},
    {0, 0, 1},
    {0, 1, 0},
    {0, 1, 1},
    {1, 0, 0},
    {1, 0, 1},
    {1, 1, 0},
    {1, 1, 1}
}};

#include "geometry/ContainmentType.hpp"
#include "../space/SpaceType.hpp"


 
