#include "LisbonBrush.hpp"

#include "../../scenes/SceneMaterialTable.hpp"

LisbonBrush::LisbonBrush(const ForestMask &mask)
    : OsmBrush(mask, kSceneLayerGroundForest003) {}
