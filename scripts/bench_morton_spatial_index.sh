#!/usr/bin/env bash
# Reproducible CPU-only benchmark for Phase 6B Task A Morton spatial index:
# canonical vs optional fixed cyclic traversal orders (identical 64^3 dense
# lattice). Writes measured wall-clock values and locality metrics under
# logs/camera-prioritized-morton/task-a/.
set -euo pipefail
cd "$(dirname "$0")/.."
LOG_DIR="${MORTON_TASK_A_LOG_DIR:-logs/camera-prioritized-morton/task-a}"
mkdir -p "$LOG_DIR"
OUT="${TMPDIR:-/tmp}/morton_spatial_index_bench"
g++ -std=c++23 -O2 -Wall -Wextra -Werror -Wno-unused-parameter -I. -Ithird_party \
    tests/morton_spatial_index_bench.cpp \
    src/geometry/octree/morton/MortonCode.cpp \
    src/geometry/octree/morton/MortonTraversalOrder.cpp \
    src/geometry/octree/morton/MortonLattice.cpp \
    src/geometry/octree/morton/ChunkMortonMapping.cpp \
    src/geometry/octree/residency/ChunkKey.cpp \
    src/geometry/octree/residency/ChunkError.cpp \
    src/geometry/octree/residency/ChunkStoreManifest.cpp \
    src/core/math/Math.cpp \
    src/core/math/geometry/AbstractBoundingBox.cpp \
    src/core/math/geometry/BoundingCube.cpp \
    src/core/math/geometry/BoundingSphere.cpp \
    -lz \
    -o "$OUT"
{
    echo "# Environment"
    uname -a
    g++ --version | head -1
    echo "hardware_threads=$(nproc)"
    grep -m1 'model name' /proc/cpuinfo || true
    echo
    "$OUT" "$LOG_DIR"
} 2>&1 | tee "$LOG_DIR/benchmark.log"
test "${PIPESTATUS[0]}" -eq 0
