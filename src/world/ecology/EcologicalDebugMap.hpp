#pragma once

#include <cstdint>
#include <vector>

#include "src/world/ecology/EcologicalDebugChannel.hpp"

class EcologicalWorld;

// CPU diagnostic map renderer over actual persistent ecological state samples.
// Previews only; no GPU resources or debug passes are added.
class EcologicalDebugMap {
public:
    static bool render(const EcologicalWorld& world,
                       EcologicalDebugChannel channel, int resolution,
                       std::vector<std::uint32_t>& rgbaPixels);
};
