#!/usr/bin/env bash
# Multi-input SDF union + whole-tree packing: field equivalence against the
# per-branch min, one AABB around the complete union, and the single-apply
# octree stamp.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/tree_union_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building tree union test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/tree_union_test.cpp \
    models/tree/TreeGeometry.cpp \
    models/tree/TreeHandler.cpp \
    models/tree/TreeGenerator.cpp \
    models/tree/AttractorField.cpp \
    models/tree/TreeGrowthEnvironment.cpp \
    models/tree/TreeSpatialGrid.cpp \
    sdf/operations/MultiUnionDistanceFunction.cpp \
    sdf/primitives/SphereDistanceFunction.cpp \
    sdf/primitives/TaperedCapsuleDistanceFunction.cpp \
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

echo "=== running ==="
"$OUT"
