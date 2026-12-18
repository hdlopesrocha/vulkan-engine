#pragma once

#include <cstdint>

#include "src/world/layers/Layer.hpp"

namespace app {

// Per-layer rendered-card count in the FoliageRenderer's ordered draw ranges,
// in scene layer order. The forest is appended last so a hidden tail can be
// trimmed with one visible-instance count.
struct FoliageLayerRange {
    Layer::Id layer = -1;
    uint32_t count = 0;
};

} // namespace app
