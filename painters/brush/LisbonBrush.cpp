#include "LisbonBrush.hpp"

#include "../../scenes/SceneMaterialTable.hpp"

LisbonBrush::LisbonBrush(const ForestMask &mask,
                         const WaterMask *waterMask)
    : OsmBrush(mask, kSceneLayerGroundForest003, waterMask,
               kSceneLayerSapphire001) {}
