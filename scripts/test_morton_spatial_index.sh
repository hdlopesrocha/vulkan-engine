#!/usr/bin/env bash
# CPU-only acceptance suite for Phase 6B Task A: canonical/optional-cyclic
# Morton spatial index, octree path conversion, hierarchical prefix intervals
# and ChunkKey/manifest lattice mapping. No Vulkan/GPU/app code is linked.
set -euo pipefail
cd "$(dirname "$0")/.."
LOG_DIR="${MORTON_TASK_A_LOG_DIR:-logs/camera-prioritized-morton/task-a}"
mkdir -p "$LOG_DIR"
OUT="${TMPDIR:-/tmp}/morton_spatial_index_test"
SANITIZE_FLAGS=()
if [ "${MORTON_TASK_A_SANITIZE:-0}" = "1" ]; then
    SANITIZE_FLAGS=(-fsanitize=address,undefined -fno-omit-frame-pointer)
fi
g++ -std=c++23 -O2 -Wall -Wextra -Werror -Wno-unused-parameter \
    "${SANITIZE_FLAGS[@]}" -I. -Ithird_party \
    tests/morton_spatial_index_test.cpp \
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
"$OUT" 2>&1 | tee "$LOG_DIR/test_morton_spatial_index.log"
test "${PIPESTATUS[0]}" -eq 0
