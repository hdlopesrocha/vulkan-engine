#pragma once

#include <cstdint>
#include <vector>

namespace chunkproto {

// On-demand tessellated chunk geometry (positions are xyz triplets, brush
// holds one brushIndex per vertex for per-vertex debug coloring; it may be
// shorter than vertCount when the sender has no per-vertex data).
struct MeshData {
    uint64_t id = 0;
    uint32_t version = 0;
    uint8_t layer = 0;
    std::vector<float> positions;   // vertCount * 3
    std::vector<uint32_t> indices;
    std::vector<int32_t> brush;     // vertCount entries (may be empty)
};

} // namespace chunkproto
