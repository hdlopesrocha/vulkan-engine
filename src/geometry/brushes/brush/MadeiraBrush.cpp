#include "src/geometry/brushes/brush/MadeiraBrush.hpp"

#include "src/geometry/materials/SceneMaterialTable.hpp"

namespace {

// The Forest Floor Material Group's own packs: the mapped laurisilva and
// plantation woodland is painted with the whole group, not one tiled pack.
constexpr int kForestFloorGroup[] = {
    kSceneLayerForestFloor004,
    kSceneLayerGroundForest002,
    kSceneLayerGroundForest003,
};

}  // namespace

MadeiraBrush::MadeiraBrush(const ForestMask &mask)
    : OsmBrush(mask, std::span<const int>(kForestFloorGroup)) {}
