#pragma once

#include <glm/glm.hpp>

#include "../../math/BrushPainter.hpp"

class ForestMask;
class WaterMask;

// Terrain painter that follows a scene's OpenStreetMap woodland mask.
//
// `Octree::apply` calls the position-aware `paint()` with the node cube centre.
// A node inside mapped woodland receives `forestMaterial`; every other node
// keeps LAND_BRUSH_INDEX so the per-vertex LandBrush classifier paints height,
// slope and biome as before. That is the OSM -> LandBrush fallback: the brush
// only overrides the area OSM actually maps.
//
// The mask raster is 100 m and the satellite terrain leaves are 128-200 m, so
// the node-centre lookup matches the painted resolution; the thin boundary
// nodes may land on either side by one leaf.
class OsmBrush : public BrushPainter {
public:
    OsmBrush(const ForestMask &mask, int forestMaterial,
             const WaterMask *waterMask = nullptr,
             int waterMaterial = -1);

    // Without a position the brush cannot consult the mask: fall back to the
    // LandBrush sentinel so the vertex classifier still paints the terrain.
    int paint(const OctreeNode &o) const override;
    int paint(const OctreeNode &o, const glm::vec3 &nodeCenter) const override;
    glm::vec3 paintHSV(const OctreeNode &o) const override;

protected:
    const ForestMask &mask_;
    int forestMaterial_ = -1;
    const WaterMask *waterMask_ = nullptr;
    int waterMaterial_ = -1;
};
