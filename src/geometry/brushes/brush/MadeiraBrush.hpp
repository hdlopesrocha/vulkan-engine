#pragma once

#include "src/geometry/brushes/brush/OsmBrush.hpp"

class ForestMask;

// Madeira terrain painter.
//
// Mapped laurisilva and plantation woodland (assets/osm/forest/madeira_forest.geojson)
// is painted with the Forest Floor Material Group (Forest_Floor_004,
// Ground_Forest_002, Ground_Forest_003 picked per cell); every node outside the
// mapped woods keeps the LandBrush sentinel, so the island's height/slope
// biomes still classify it.
class MadeiraBrush : public OsmBrush {
public:
    explicit MadeiraBrush(const ForestMask &mask);
};
