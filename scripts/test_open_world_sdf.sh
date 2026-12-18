#!/usr/bin/env bash
# Build and run the standalone OpenWorldSurface fBM SDF test.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/open_world_sdf_test"

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/open_world_sdf_test.cpp \
    math/OpenWorldSurface.cpp \
    scenes/OpenWorldTerrainConfig.cpp \
    sdf/core/SDF.cpp \
    sdf/operations/IntersectedDistanceFunction.cpp \
    sdf/primitives/BoxDistanceFunction.cpp \
    math/geometry/Transformation.cpp \
    math/geometry/BoundingSphere.cpp \
    math/geometry/BoundingCube.cpp \
    math/geometry/BoundingBox.cpp \
    math/geometry/AbstractBoundingBox.cpp \
    math/geometry/Geometry.cpp \
    math/Math.cpp \
    -lstb -lz \
    -o "$OUT"

"$OUT"
