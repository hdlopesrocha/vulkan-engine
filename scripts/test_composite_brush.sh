#!/usr/bin/env bash
# Recursive composite SDF brushes: CPU evaluation, compilation, validation,
# serialization, caching and a CPU twin of the GLSL GPU evaluator.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/composite_brush_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building composite brush test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/composite_brush_test.cpp \
    sdf/composition/CompositeBrush.cpp \
    sdf/composition/CompositeBrushCompiler.cpp \
    sdf/composition/CompositeBrushEvaluator.cpp \
    sdf/composition/CompositeBrushSdf.cpp \
    sdf/composition/CompositeBrushSerializer.cpp \
    sdf/composition/CompositePrimitive.cpp \
    sdf/composition/BrushSdfFunctionBundle.cpp \
    sdf/core/SDF.cpp \
    sdf/effects/SignedDistanceEffect.cpp \
    sdf/effects/PerlinDistortDistanceEffect.cpp \
    sdf/effects/PerlinCarveDistanceEffect.cpp \
    sdf/effects/SineDistortDistanceEffect.cpp \
    sdf/effects/VoronoiCarveDistanceEffect.cpp \
    sdf/effects/RidgedNoiseDistortDistanceEffect.cpp \
    sdf/effects/RidgedNoiseCarveDistanceEffect.cpp \
    sdf/operations/SweepSignedDistanceFunction.cpp \
    sdf/primitives/SphereDistanceFunction.cpp \
    sdf/primitives/BoxDistanceFunction.cpp \
    sdf/primitives/CapsuleDistanceFunction.cpp \
    sdf/primitives/TaperedCapsuleDistanceFunction.cpp \
    sdf/primitives/PrismDistanceFunction.cpp \
    sdf/primitives/OctahedronDistanceFunction.cpp \
    sdf/primitives/PyramidDistanceFunction.cpp \
    sdf/primitives/TorusDistanceFunction.cpp \
    sdf/primitives/ConeDistanceFunction.cpp \
    sdf/primitives/CylinderDistanceFunction.cpp \
    sdf/primitives/TaperedCylinderDistanceFunction.cpp \
    sdf/primitives/TetrahedronDistanceFunction.cpp \
    sdf/primitives/TriangleDistanceFunction.cpp \
    sdf/primitives/SvgPolygonDistanceFunction.cpp \
    sdf/primitives/SvgShape.cpp \
    math/geometry/Transformation.cpp \
    math/geometry/BoundingSphere.cpp \
    math/geometry/BoundingCube.cpp \
    math/geometry/BoundingBox.cpp \
    math/geometry/AbstractBoundingBox.cpp \
    math/geometry/Geometry.cpp \
    math/Math.cpp \
    -lstb -lz \
    -o "$OUT"

echo "=== running ==="
"$OUT"
