#!/usr/bin/env bash
# Build and run the standalone CPU benchmark for the Open World Fibonacci
# Curves terrain generator (network, spatial bins, grid bake, queries, memory).
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/fibonacci_terrain_benchmark"
g++ -std=c++23 -O2 -Wall -Wextra -I. -Ithird_party \
    tests/fibonacci_terrain_benchmark.cpp \
    src/world/terrain/TerrainColumnGrid.cpp \
    src/world/terrain/FibonacciTerrainParameters.cpp \
    src/world/terrain/FibonacciTerrainCurve.cpp \
    src/world/terrain/FibonacciCurveNetwork.cpp \
    src/world/terrain/FibonacciTerrainSurface.cpp \
    src/world/scenes/OpenWorldTerrainConfig.cpp \
    src/core/math/geometry/Transformation.cpp \
    src/core/math/geometry/BoundingSphere.cpp \
    src/core/math/geometry/BoundingCube.cpp \
    src/core/math/geometry/BoundingBox.cpp \
    src/core/math/geometry/AbstractBoundingBox.cpp \
    src/core/math/geometry/Geometry.cpp \
    src/core/math/Math.cpp \
    -lstb -lz \
    -o "$OUT"

"$OUT"
