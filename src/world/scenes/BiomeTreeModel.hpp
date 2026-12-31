#pragma once

#include <cstdint>
#include <memory>

#include "src/world/botanical/BotanicalMaterialBinding.hpp"
#include "src/world/layers/LayerImpostorAtlas.hpp"
#include "src/world/scenes/BiomeTreeAtlasArtifact.hpp"
#include "src/world/scenes/BiomeTreeGeometryArtifact.hpp"

namespace tree {
class TreeHandler;
}

namespace sceneforest {

// One immutable material view of a shared geometry/atlas tree model. `tree`,
// `atlas` and `seedBase` remain direct compatibility aliases for existing
// consumers; `geometry` and `atlasArtifact` are the canonical cache-owned
// artifacts. `materials` is the semantic six-slot binding for this view (empty
// only for explicit legacy/non-semantic compatibility paths such as
// PlantCache). PlantCache/editor consumers may populate only the legacy direct
// fields and leave `geometry`/`atlasArtifact` null.
struct BiomeTreeModel {
    std::shared_ptr<const tree::TreeHandler> tree;
    std::shared_ptr<const LayerImpostorAtlas> atlas;
    uint32_t seedBase = 0;
    float worldHeight = 1.0f;
    // Legacy scalar compatibility field. Never authoritative for a non-empty
    // semantic binding; retained for legacy v1/v2 and raw test/editor callers.
    int trunkMaterial = -1;

    BotanicalMaterialBinding materials;
    // Effective material-group foliage scalar for card construction. Cached
    // geometry handlers may be shared across material-only views, so callers
    // must pass this view value to FoliageSystem::buildTemplate() instead of
    // reading tree->params.foliage.windResponse from shared geometry.
    float foliageWindResponse = 1.0f;
    std::shared_ptr<const BiomeTreeGeometryArtifact> geometry;
    std::shared_ptr<const BiomeTreeAtlasArtifact> atlasArtifact;
    std::uint64_t geometryKey = 0;
    std::uint64_t atlasKey = 0;
    std::uint64_t materialKey = 0;
    std::uint64_t viewKey = 0;
};

} // namespace sceneforest
