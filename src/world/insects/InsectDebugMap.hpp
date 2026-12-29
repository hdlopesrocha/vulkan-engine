#pragma once

#include <cstdint>
#include <vector>

#include "src/world/insects/InsectDebugChannel.hpp"

class InsectEcologyWorld;

class InsectDebugMap {
public:
    static bool render(const InsectEcologyWorld& world,
                       InsectDebugChannel channel, int resolution,
                       std::vector<std::uint32_t>& rgbaPixels);
};
