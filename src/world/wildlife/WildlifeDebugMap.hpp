#pragma once

#include <cstdint>
#include <vector>

#include "src/world/wildlife/WildlifeDebugChannel.hpp"

class WildlifeWorld;

// CPU diagnostic map over real persistent wildlife/environment state. No GPU
// resources or debug passes are added.
class WildlifeDebugMap {
public:
    static bool render(const WildlifeWorld& world, WildlifeDebugChannel channel,
                       int resolution, std::vector<std::uint32_t>& rgbaPixels);
};
