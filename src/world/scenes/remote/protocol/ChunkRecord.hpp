#pragma once

#include <cstdint>

namespace chunkproto {

struct ChunkRecord {
    uint64_t id = 0;
    float minX = 0.0f, minY = 0.0f, minZ = 0.0f;
    float size = 0.0f;
    uint32_t level = 0;
    uint8_t lod = 0;
    uint8_t chunkLod = 0;
    uint8_t isLeaf = 0;
    uint8_t spaceType = 1;
    uint8_t layer = 0;
    uint32_t version = 0;
    int32_t brushIndex = 0;
    float sdf[8] = {0,0,0,0,0,0,0,0};
};

} // namespace chunkproto
