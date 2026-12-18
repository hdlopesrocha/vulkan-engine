#include "src/geometry/octree/ShapeArgs.hpp"
#include "src/geometry/octree/OctreeNodeData.hpp"

ShapeArgs::ShapeArgs(const SignedDistanceOperation &operation_, const SignedDistanceFunction &function_, const BrushPainter &painter_, const TextureCoordPainter &coordPainter_, const Simplifier &simplifier_, float minSize_)
    : operation(&operation_), function(function_), painter(painter_), coordPainter(coordPainter_), simplifier(simplifier_), minSize(minSize_)
    , heightField(function_.heightFieldSurface())
{
}
