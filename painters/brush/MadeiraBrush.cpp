#include "MadeiraBrush.hpp"

#include "../../scenes/SceneMaterialTable.hpp"

MadeiraBrush::MadeiraBrush(const ForestMask &mask)
    : OsmBrush(mask, kSceneLayerForestFloor004) {}
