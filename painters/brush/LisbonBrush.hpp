#pragma once

#include "OsmBrush.hpp"

class ForestMask;

// Lisbon terrain painter.
//
// Mapped woodland (osm/forest/lisbon_forest.geojson: Monsanto, the Tagus
// plantations and the oak woods) is painted as Ground_Forest_003; every node
// outside the mapped woods keeps the LandBrush sentinel, so the hill/valley
// biomes still classify it.
class LisbonBrush : public OsmBrush {
public:
    explicit LisbonBrush(const ForestMask &mask,
                         const WaterMask *waterMask = nullptr);
};
