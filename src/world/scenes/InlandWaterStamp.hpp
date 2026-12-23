#pragma once

#include <cstddef>

#include "src/core/math/HeightFieldColumn.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/sdf/core/HeightFieldSurface.hpp"
#include "src/world/landmarks/infrastructure/OsmWaterAreas.hpp"

class BrushPainter;
class TextureCoordPainter;
struct RiverSurfaceConfig;

// Stamps the OSM inland-water extract into a scene's TRANSPARENT layer.
//
// Only lakes, ponds and reservoirs are stamped here: each polygon ring becomes
// a thin water prism filled to the highest DEM shore in the ring (a single
// centre sample buries sloping Madeira reservoirs) and sized with `radiusBoost`
// extra metres on every edge. Every lake uses SimpleBrush(1), so the water is
// rendered by the water pass just like the sea slab, and every lake is stamped
// on 8 m tiles (or the terrain tile when that is finer) instead of the coarse
// terrain leaves Lisbon (125 m) and Madeira (200 m) use.
//
// Rivers are NOT stamped into the transparent layer any more: see
// paintInlandRivers(), which paints them into the opaque terrain octree with
// PaintSignedDistanceOperation so the terrain surface composites a procedural
// flowing water texture (shaders/includes/octree/RiverSurface.glsl) without
// carving or adding a second water volume.
//
// The solid terrain is deliberately left alone by lake stamping: deleting the
// water footprint out of the opaque octree breaks the SDF raymarch over the
// whole refined region (the carved cells stop rendering and the ocean slab
// shows through), so the lake volumes are sized to be visible without cutting
// the terrain.
size_t stampInlandWater(const OsmWaterAreas& water,
                        const HeightFieldSurface& height,
                        Octree& transparentLayer,
                        Octree::OctreeNodeDataHandler& transparentUpdateHandler,
                        Octree::OctreeNodeDataHandler& transparentDeleteHandler,
                        float radiusBoost,
                        float terrainTileSize,
                        const Simplifier& simplifier);

// Paints river corridors into the OPAQUE terrain octree.
//
// Each OSM river/stream/canal centreline longer than the visibility threshold
// is resampled every 10 m, widened to at least config.width metres (a wider OSM
// `width` tag wins) and swept as a RoadDistanceFunction ribbon whose vertical
// slab covers the terrain surface across the ribbon width. The ribbon is
// applied with PaintSignedDistanceOperation, which leaves every stored SDF
// value untouched (min(existing, max(existing, shape)) == existing) and only
// repaints the touched terrain nodes down to min(terrainTileSize, config.tile).
//
// `terrainBrush` is wrapped in RiverPaintBrush, which keeps the underlying
// terrain material classification (woodland material or LAND_BRUSH_INDEX)
// while writing the reserved river HSV marker consumed by the RiverSurface
// shader helper. `terrainPainter` preserves the scene's triplanar mapping
// state. No transparent water layer is touched and no geometry is carved.
//
// Returns the number of rivers painted (disabled config / no rivers -> 0).
size_t paintInlandRivers(const OsmWaterAreas& water,
                         const HeightFieldSurface& height,
                         Octree& opaqueLayer,
                         Octree::OctreeNodeDataHandler& opaqueUpdateHandler,
                         Octree::OctreeNodeDataHandler& opaqueDeleteHandler,
                         const BrushPainter& terrainBrush,
                         const TextureCoordPainter& terrainPainter,
                         const RiverSurfaceConfig& config,
                         float terrainTileSize,
                         const Simplifier& simplifier);

// Runtime radius boost (metres). Defaults to 28 m (4 m base + 24 m extra for
// visibility at the coarse terrain leaves); headless captures can override it
// with VULKAN_OSM_WATER_RADIUS=<metres>.
float osmWaterRadiusBoost();
