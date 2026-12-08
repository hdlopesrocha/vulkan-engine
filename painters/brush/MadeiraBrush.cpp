#include "MadeiraBrush.hpp"

#include "../../scenes/SceneMaterialTable.hpp"

MadeiraBrush::MadeiraBrush(const ForestMask &mask,
                          const WaterMask *waterMask)
    : OsmBrush(mask, kSceneLayerForestFloor004, waterMask,
               kSceneLayerSapphire001) {}
