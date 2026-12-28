#pragma once

#include <cstddef>

#include "src/geometry/octree/Octree.hpp"

class BrushPainter;
class HydrologyField;
class TextureCoordPainter;
class Simplifier;

// Existing-water integration helpers for generated hydrology. Rivers are
// painted into the opaque terrain octree with PaintSignedDistanceOperation and
// RiverPaintBrush (the existing RiverSurface.glsl marker path; stored SDF
// values are unchanged), driven by a precomputed corridor distance raster from
// HydrologyField centerlines/widths. Lakes are stamped into the existing
// transparent water octree layer as static prisms at their derived water
// surface elevation using a grid-derived footprint/depth raster and the
// existing SimpleBrush(1)/AddSignedDistanceOperation water renderer path.
// Neither helper carves or flattens terrain or adds a second water renderer.
std::size_t paintHydrologyRivers(
    const HydrologyField& hydrology, const BrushPainter& terrainBrush,
    const TextureCoordPainter& terrainPainter, Octree& opaqueLayer,
    Octree::OctreeNodeDataHandler& updateHandler,
    Octree::OctreeNodeDataHandler& deleteHandler, float terrainTileSize,
    const Simplifier& simplifier);

std::size_t stampHydrologyLakes(
    const HydrologyField& hydrology, Octree& transparentLayer,
    Octree::OctreeNodeDataHandler& updateHandler,
    Octree::OctreeNodeDataHandler& deleteHandler, float terrainTileSize,
    const Simplifier& simplifier);
