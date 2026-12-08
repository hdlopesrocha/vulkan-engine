#pragma once

#include "../math/BrushPainter.hpp"
#include "../models/infrastructure/OsmWaterAreas.hpp"
#include "../sdf/core/HeightFieldSurface.hpp"
#include "../space/Octree.hpp"
#include "../space/Simplifier.hpp"

// Stamps the OSM inland-water extract into a scene's TRANSPARENT layer and
// carves the matching hollow out of its OPAQUE layer.
//
// Lakes become thin polygon prisms at the highest DEM shore in their ring
// (a single centre sample buried sloping Madeira reservoirs); rivers become
// short RoadDistanceFunction ribbons following the sampled DEM. Every feature
// uses SimpleBrush(1), so the water is rendered by the water pass just like
// the sea slab. The carve reuses the same rings/spline, slightly widened and
// deepened to the terrain leaf size, so the solid cannot cover the water.
// `radiusBoost` is extra metres added to each lake edge and river bank (both
// the transparent water and its solid carve); it makes small inland features
// visible at the coarse terrain leaf resolution.
size_t stampInlandWater(const OsmWaterAreas& water,
                        const HeightFieldSurface& height,
                        Octree& transparentLayer,
                        Octree::OctreeNodeDataHandler& transparentUpdateHandler,
                        Octree::OctreeNodeDataHandler& transparentDeleteHandler,
                        Octree& opaqueLayer,
                        Octree::OctreeNodeDataHandler& opaqueUpdateHandler,
                        Octree::OctreeNodeDataHandler& opaqueDeleteHandler,
                        const BrushPainter& terrainBrush,
                        float radiusBoost,
                        float minSize,
                        const Simplifier& simplifier);

// Runtime radius boost (metres). Defaults to 4 m; headless captures can
// override it with VULKAN_OSM_WATER_RADIUS=<metres>.
float osmWaterRadiusBoost();
