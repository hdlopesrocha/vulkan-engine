#pragma once

#include <cstdint>

#include "../utils/Layer.hpp"

namespace app {

// Per-layer card range in the flat FoliageRenderer instance buffer, in scene
// layer order. The forest is appended last so a hidden tail can be trimmed with
// one visible-instance count.
struct FoliageLayerRange {
    Layer::Id layer = -1;
    uint32_t count = 0;
};

} // namespace app
