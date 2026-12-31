#pragma once

#include <cstdint>
#include <memory>

#include "src/world/layers/LayerImpostorAtlas.hpp"

namespace sceneforest {

// Immutable impostor atlas artifact shared by material views. The atlas key
// encodes all current bake inputs (geometry key, family, seed base and tint).
struct BiomeTreeAtlasArtifact {
    std::shared_ptr<const LayerImpostorAtlas> atlas;
    std::uint64_t atlasKey = 0;
};

} // namespace sceneforest
