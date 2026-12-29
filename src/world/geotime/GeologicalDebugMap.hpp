#pragma once

#include <cstdint>
#include <vector>

#include "src/world/geotime/GeologicalDebugChannel.hpp"
#include "src/world/geotime/GeologicalState.hpp"

// CPU diagnostic map renderer used by the Open World widget and offline map
// generation. Colors are derived from actual GeologicalState sample fields.
class GeologicalDebugMap {
public:
    static bool render(const GeologicalState& state,
                       GeologicalDebugChannel channel, int resolution,
                       std::vector<std::uint32_t>& rgbaPixels);
};
