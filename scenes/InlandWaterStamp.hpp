#pragma once

#include "../models/infrastructure/OsmWaterAreas.hpp"
#include "../sdf/core/HeightFieldSurface.hpp"
#include "../space/Octree.hpp"
#include "../space/Simplifier.hpp"

// Stamps the OSM inland-water extract into a scene's TRANSPARENT layer.
//
// Lakes become thin polygon prisms at their DEM water level; rivers become
// short RoadDistanceFunction ribbons following the sampled DEM. Every feature
// uses SimpleBrush(1), so the water is rendered by the water pass just like
// the sea slab. The opaque terrain is untouched: mapped rivers and lakes sit
// just above the surface instead of repainting the solid layer.
size_t stampInlandWater(const OsmWaterAreas& water,
                        const HeightFieldSurface& height,
                        Octree& transparentLayer,
                        Octree::OctreeNodeDataHandler& updateHandler,
                        Octree::OctreeNodeDataHandler& deleteHandler,
                        float minSize,
                        const Simplifier& simplifier);
