#pragma once

#include <cstdint>
#include <string>

namespace chunkproto {

// Scene-level metadata for render clients (LoD rung gate setup + layer
// directory). One entry per layer; rootChunkLod uses the stored
// +1-shifted representation; renderer is 0 (Solid) / 1 (Water).
struct SceneMetaLayer {
    uint8_t layer = 0;
    float rootMinX = 0.0f, rootMinY = 0.0f, rootMinZ = 0.0f;
    float rootLen = 0.0f;
    float chunkSize = 0.0f;
    uint8_t rootChunkLod = 0;
    uint8_t renderer = 0;
    std::string name;
};

} // namespace chunkproto
