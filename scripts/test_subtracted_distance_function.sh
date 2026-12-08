#!/usr/bin/env bash
# Build and run the standalone SubtractedDistanceFunction test.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/subtracted_distance_function_test"

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/subtracted_distance_function_test.cpp \
    sdf/operations/SubtractedDistanceFunction.cpp \
    sdf/primitives/SphereDistanceFunction.cpp \
    sdf/primitives/BoxDistanceFunction.cpp \
    math/geometry/Transformation.cpp \
    math/geometry/BoundingSphere.cpp \
    math/geometry/BoundingCube.cpp \
    math/geometry/BoundingBox.cpp \
    math/geometry/AbstractBoundingBox.cpp \
    math/geometry/Geometry.cpp \
    math/Math.cpp \
    -lz \
    -o "$OUT"

"$OUT"
