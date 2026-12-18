#!/usr/bin/env bash
# Build and run the standalone UnitedDistanceFunction test.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/united_distance_function_test"

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/united_distance_function_test.cpp \
    src/geometry/sdf/operations/UnitedDistanceFunction.cpp \
    src/geometry/sdf/primitives/SphereDistanceFunction.cpp \
    src/core/math/geometry/Transformation.cpp \
    src/core/math/geometry/BoundingSphere.cpp \
    src/core/math/geometry/BoundingCube.cpp \
    src/core/math/geometry/BoundingBox.cpp \
    src/core/math/geometry/AbstractBoundingBox.cpp \
    src/core/math/geometry/Geometry.cpp \
    src/core/math/Math.cpp \
    -lz \
    -o "$OUT"

"$OUT"
