#pragma once

#include <cstdint>

// Generated runtime stamp for one botanical layer. Kept separate from
// BotanicalLayerConfig so generated state never leaks into saved configuration.
struct BotanicalLayerRuntime {
    std::uint64_t geometryRevision = 0u;
    std::uint64_t materialRevision = 0u;
    std::uint32_t appliedLayerVersion = 0u;
    bool geometryDirty = false;
    bool materialDirty = false;
};
