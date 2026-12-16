#!/usr/bin/env bash
# CPU-only regression test for material inheritance when Paint subdivides
# coarse existing octree surface leaves. No app, GPU, assets or window.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/octree_paint_refine_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/octree_paint_refine_test.cpp \
    sdf/primitives/BoxDistanceFunction.cpp \
    sdf/operations/MultiUnionDistanceFunction.cpp \
    sdf/core/SDF.cpp \
    space/Octree.cpp \
    space/OctreeAllocator.cpp \
    space/ChildBlock.cpp \
    space/NodeOperationResult.cpp \
    space/OctreeNode.cpp \
    space/OctreeNodeData.cpp \
    space/OctreeNodeFrame.cpp \
    space/ShapeArgs.cpp \
    space/Simplifier.cpp \
    space/ThreadPool.cpp \
    math/BrushPainter.cpp \
    math/TextureCoordPainter.cpp \
    math/Math.cpp \
    math/geometry/AbstractBoundingBox.cpp \
    math/geometry/BoundingBox.cpp \
    math/geometry/BoundingCube.cpp \
    math/geometry/BoundingSphere.cpp \
    math/geometry/Geometry.cpp \
    math/geometry/Ray.cpp \
    math/geometry/Transformation.cpp \
    painters/brush/SimpleBrush.cpp \
    painters/textureCoordinates/TriplanarMappingPainter.cpp \
    -pthread -lstb -lz \
    -o "$OUT"

"$OUT"
