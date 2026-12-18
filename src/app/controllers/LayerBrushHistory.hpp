#pragma once

#include <cstdint>
#include <vector>

#include "src/app/controllers/BrushHistoryEvent.hpp"

namespace app {

// Compressed base octree snapshot plus the ordered brush events that replay it.
struct LayerBrushHistory {
    bool hasBase = false;
    std::vector<uint8_t> baseSnapshot;  // zlib-compressed OctreeFile stream
    uint64_t baseRawBytes = 0;
    std::vector<BrushHistoryEvent> events;
};

} // namespace app
