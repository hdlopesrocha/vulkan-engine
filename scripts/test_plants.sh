#!/usr/bin/env bash
# CPU-only desert plant test: Fibonacci helpers, plant catalogue metadata,
# deterministic generation for cactus/agave/yucca/sunflower and whole-plant
# capsule geometry packaging. No Vulkan device, window or assets.
#
# Usage: scripts/test_plants.sh
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/plant_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building plant test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/plant_test.cpp \
    models/plants/Fibonacci.cpp \
    models/plants/PlantFamily.cpp \
    models/plants/PlantGenerator.cpp \
    models/plants/PlantInfo.cpp \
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
