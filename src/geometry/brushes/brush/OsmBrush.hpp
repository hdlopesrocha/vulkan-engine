#pragma once

#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/BrushPainter.hpp"

class ForestMask;

// Terrain painter that follows a scene's OpenStreetMap woodland mask.
//
// `Octree::apply` calls the position-aware `paint()` with the node cube centre.
// A node inside mapped woodland receives one of the brush's forest materials;
// every other node keeps LAND_BRUSH_INDEX so the per-vertex LandBrush
// classifier paints height, slope and biome as before. That is the OSM ->
// LandBrush fallback: the brush only overrides the area OSM actually maps.
//
// Passing several materials paints the whole Material Group they belong to:
// the pick is a deterministic hash of the node centre, so neighbouring cells
// alternate between the group's packs and the woodland reads as the blended
// group instead of one repeating texture. All members must belong to the same
// group (they share its mixer, vegetation rules and tree density band).
//
// The mask raster is 100 m and the satellite terrain leaves are 128-200 m, so
// the node-centre lookup matches the painted resolution; the thin boundary
// nodes may land on either side by one leaf.
class OsmBrush : public BrushPainter {
public:
    OsmBrush(const ForestMask &mask, int forestMaterial);
    OsmBrush(const ForestMask &mask, std::span<const int> forestMaterials);

    // Without a position the brush cannot consult the mask: fall back to the
    // LandBrush sentinel so the vertex classifier still paints the terrain.
    int paint(const OctreeNode &o) const override;
    int paint(const OctreeNode &o, const glm::vec3 &nodeCenter) const override;
    glm::vec3 paintHSV(const OctreeNode &o) const override;

protected:
    const ForestMask &mask_;
    std::vector<int> forestMaterials_;
};
