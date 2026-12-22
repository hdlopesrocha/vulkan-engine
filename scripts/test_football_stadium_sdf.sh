#!/usr/bin/env bash
# CPU acceptance test for the reusable football-stadium SDF fields, the
# built-in composite brush catalog and the generic SDF impostor baker.
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/football-stadium
OUT="${TMPDIR:-/tmp}/football_stadium_sdf_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/football_stadium_sdf_test.cpp \
    src/geometry/sdf/composition/CompositeBrush.cpp \
    src/geometry/sdf/composition/CompositeBrushCompiler.cpp \
    src/geometry/sdf/composition/CompositeBrushEvaluator.cpp \
    src/geometry/sdf/composition/CompositeBrushSdf.cpp \
    src/geometry/sdf/composition/CompositeBrushSerializer.cpp \
    src/geometry/sdf/composition/CompositePrimitive.cpp \
    src/geometry/sdf/composition/BrushSdfFunctionBundle.cpp \
    src/geometry/sdf/composition/BrushEntryJson.cpp \
    src/geometry/sdf/core/SDF.cpp \
    src/geometry/sdf/operations/FiniteRepetitionDistanceFunction.cpp \
    src/geometry/sdf/effects/SignedDistanceEffect.cpp \
    src/geometry/sdf/effects/PerlinDistortDistanceEffect.cpp \
    src/geometry/sdf/effects/PerlinCarveDistanceEffect.cpp \
    src/geometry/sdf/effects/SineDistortDistanceEffect.cpp \
    src/geometry/sdf/effects/VoronoiCarveDistanceEffect.cpp \
    src/geometry/sdf/effects/RidgedNoiseDistortDistanceEffect.cpp \
    src/geometry/sdf/effects/RidgedNoiseCarveDistanceEffect.cpp \
    src/geometry/sdf/operations/SweepSignedDistanceFunction.cpp \
    src/geometry/sdf/primitives/SphereDistanceFunction.cpp \
    src/geometry/sdf/primitives/BoxDistanceFunction.cpp \
    src/geometry/sdf/primitives/CapsuleDistanceFunction.cpp \
    src/geometry/sdf/primitives/TaperedCapsuleDistanceFunction.cpp \
    src/geometry/sdf/primitives/PrismDistanceFunction.cpp \
    src/geometry/sdf/primitives/OctahedronDistanceFunction.cpp \
    src/geometry/sdf/primitives/PyramidDistanceFunction.cpp \
    src/geometry/sdf/primitives/TorusDistanceFunction.cpp \
    src/geometry/sdf/primitives/ConeDistanceFunction.cpp \
    src/geometry/sdf/primitives/CylinderDistanceFunction.cpp \
    src/geometry/sdf/primitives/TaperedCylinderDistanceFunction.cpp \
    src/geometry/sdf/primitives/TetrahedronDistanceFunction.cpp \
    src/geometry/sdf/primitives/TriangleDistanceFunction.cpp \
    src/geometry/sdf/primitives/SvgPolygonDistanceFunction.cpp \
    src/geometry/sdf/primitives/SvgShape.cpp \
    src/geometry/sdf/primitives/StadiumBowlDistanceFunction.cpp \
    src/geometry/sdf/primitives/TerracedStandDistanceFunction.cpp \
    src/geometry/sdf/primitives/GoalNetDistanceFunction.cpp \
    src/geometry/sdf/primitives/StadiumRoofDistanceFunction.cpp \
    src/world/layers/SdfModelImpostor.cpp \
    src/core/animation/AnimationJson.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/math/geometry/Transformation.cpp \
    src/core/math/geometry/BoundingSphere.cpp \
    src/core/math/geometry/BoundingCube.cpp \
    src/core/math/geometry/BoundingBox.cpp \
    src/core/math/geometry/AbstractBoundingBox.cpp \
    src/core/math/geometry/Geometry.cpp \
    src/core/math/Math.cpp \
    -lstb -lz -lpthread \
    -o "$OUT"

"$OUT" | tee logs/football-stadium/cpu_sdf_test.log
