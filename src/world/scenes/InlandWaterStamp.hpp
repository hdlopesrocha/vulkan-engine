#pragma once

#include "src/core/math/BrushPainter.hpp"
#include "src/world/landmarks/infrastructure/OsmWaterAreas.hpp"
#include "src/core/math/HeightFieldColumn.hpp"
#include "src/geometry/sdf/core/HeightFieldSurface.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"

// Stamps the OSM inland-water extract into a scene's TRANSPARENT layer.
//
// Lakes become thin polygon prisms filled to the highest DEM shore in their
// ring (a single centre sample buries sloping Madeira reservoirs); rivers
// become RoadDistanceFunction (road SDF) ribbons. The OSM centreline is first
// resampled every 10 m and each section is filled to the highest terrain
// across the ribbon (45-degree-clamped slope times half width) plus a
// longitudinal max window, so the surface bridges the terrain cells between
// samples instead of breaking into dots. Every feature uses SimpleBrush(1), so the water is
// rendered by the water pass just like the sea slab, and every feature is
// stamped on 8 m tiles (or the terrain tile when that is finer) instead of the
// coarse terrain leaves Lisbon (125 m) and Madeira (200 m) use.
//
// The solid terrain is deliberately left alone: deleting the water footprint
// out of the opaque octree breaks the SDF raymarch over the whole refined
// region (the carved cells stop rendering and the ocean slab shows through),
// so the water volumes are sized to be visible without cutting the terrain.
// `radiusBoost` is extra metres added to each lake edge and river bank.
size_t stampInlandWater(const OsmWaterAreas& water,
                        const HeightFieldSurface& height,
                        Octree& transparentLayer,
                        Octree::OctreeNodeDataHandler& transparentUpdateHandler,
                        Octree::OctreeNodeDataHandler& transparentDeleteHandler,
                        float radiusBoost,
                        float terrainTileSize,
                        const Simplifier& simplifier);

// Runtime radius boost (metres). Defaults to 28 m (4 m base + 24 m extra for
// visibility at the coarse terrain leaves); headless captures can override it
// with VULKAN_OSM_WATER_RADIUS=<metres>.
float osmWaterRadiusBoost();
