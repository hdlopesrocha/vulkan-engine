#include "src/geometry/brushes/brush/LisbonBrush.hpp"

#include "src/geometry/materials/SceneMaterialTable.hpp"

namespace {

// The Forest Floor Material Group's own packs: the mapped Tagus plantations
// and oak woods are painted with the whole group, not one tiled pack.
constexpr int kForestFloorGroup[] = {
    kSceneLayerGroundForest003,
    kSceneLayerGroundForest002,
    kSceneLayerForestFloor004,
};

}  // namespace

LisbonBrush::LisbonBrush(const ForestMask &mask)
    : OsmBrush(mask, std::span<const int>(kForestFloorGroup)) {}
