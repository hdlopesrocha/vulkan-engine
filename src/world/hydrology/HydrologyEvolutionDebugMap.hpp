#pragma once

#include <cstdint>
#include <vector>

#include "src/world/hydrology/HydrologyEvolutionDebugChannel.hpp"
#include "src/world/hydrology/HydrologyEvolutionField.hpp"

// CPU diagnostic map renderer over actual evolved hydrology samples.
class HydrologyEvolutionDebugMap {
public:
    static bool render(const HydrologyEvolutionField& field,
                       HydrologyEvolutionDebugChannel channel, int resolution,
                       std::vector<std::uint32_t>& rgbaPixels);
};
