#pragma once

#include <cstdint>
#include <memory>

#include "src/world/layers/LayerImpostorAtlas.hpp"

namespace tree {
class TreeHandler;
}

namespace sceneforest {

// One baked (family, generation) tree shared by every scene forest. `tree`
// provides the branch SDF and leaf-card clusters; `atlas` is the immutable
// impostor atlas. The per-scene build only creates instance lists and stamps
// the SDF, never re-generates or re-bakes the model.
struct BiomeTreeModel {
    std::shared_ptr<const tree::TreeHandler> tree;
    std::shared_ptr<const LayerImpostorAtlas> atlas;
    uint32_t seedBase = 0;
    float worldHeight = 1.0f;
    int trunkMaterial = -1;
};

} // namespace sceneforest
