#pragma once

#include "OsmBrush.hpp"

class ForestMask;

// Madeira terrain painter.
//
// Mapped laurisilva and plantation woodland (osm/forest/madeira_forest.geojson)
// is painted as Forest_Floor_004; every node outside the mapped woods keeps the
// LandBrush sentinel, so the island's height/slope biomes still classify it.
class MadeiraBrush : public OsmBrush {
public:
    explicit MadeiraBrush(const ForestMask &mask,
                          const WaterMask *waterMask = nullptr);
};
