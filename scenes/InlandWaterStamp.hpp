#pragma once

#include "../math/BrushPainter.hpp"
#include "../models/infrastructure/OsmWaterAreas.hpp"
#include "../sdf/core/HeightFieldSurface.hpp"
#include "../space/Octree.hpp"
#include "../space/Simplifier.hpp"

// Stamps the OSM inland-water extract into a scene's TRANSPARENT layer and
// carves the matching hollow out of its OPAQUE layer.
//
// Lakes become thin polygon prisms at their DEM water level; rivers become
// short RoadDistanceFunction ribbons following the sampled DEM. Every feature
// uses SimpleBrush(1), so the water is rendered by the water pass just like
// the sea slab. The carve reuses the same rings/spline, slightly widened and
// deepened to the terrain leaf size, so the solid cannot cover the water.
size_t stampInlandWater(const OsmWaterAreas& water,
                        const HeightFieldSurface& height,
                        Octree& transparentLayer,
                        Octree::OctreeNodeDataHandler& transparentUpdateHandler,
                        Octree::OctreeNodeDataHandler& transparentDeleteHandler,
                        Octree& opaqueLayer,
                        Octree::OctreeNodeDataHandler& opaqueUpdateHandler,
                        Octree::OctreeNodeDataHandler& opaqueDeleteHandler,
                        const BrushPainter& terrainBrush,
                        float minSize,
                        const Simplifier& simplifier);
