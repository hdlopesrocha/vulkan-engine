#pragma once

#include "src/geometry/brushes/brush/OsmBrush.hpp"

class ForestMask;

// Lisbon terrain painter.
//
// Mapped woodland (assets/osm/forest/lisbon_forest.geojson: Monsanto, the Tagus
// plantations and the oak woods) is painted with the Forest Floor Material
// Group (Ground_Forest_003, Ground_Forest_002, Forest_Floor_004 picked per
// cell); every node outside the mapped woods keeps the LandBrush sentinel, so
// the hill/valley biomes still classify it.
class LisbonBrush : public OsmBrush {
public:
    explicit LisbonBrush(const ForestMask &mask);
};
