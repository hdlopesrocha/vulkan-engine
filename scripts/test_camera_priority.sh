#!/usr/bin/env bash
# CPU-only acceptance suite for Phase 6B Task B: camera snapshot validation,
# AABB distance/depth, conservative frustum classification, projected pixel
# footprint/LOD, readiness and deterministic priority ordering.
set -euo pipefail
cd "$(dirname "$0")/.."
LOG_DIR="${MORTON_TASK_B_LOG_DIR:-logs/camera-prioritized-morton/task-b}"
mkdir -p "$LOG_DIR"
OUT="${TMPDIR:-/tmp}/camera_priority_test"
SANITIZE_FLAGS=()
if [ "${CAMERA_PRIORITY_SANITIZE:-0}" = "1" ]; then
    SANITIZE_FLAGS=(-fsanitize=address,undefined -fno-omit-frame-pointer)
fi
g++ -std=c++23 -O2 -Wall -Wextra -Werror -Wno-unused-parameter \
    "${SANITIZE_FLAGS[@]}" -I. -Ithird_party \
    tests/camera_priority_test.cpp \
    src/geometry/octree/traversal/CameraPrioritySnapshot.cpp \
    src/geometry/octree/traversal/CellPriority.cpp \
    src/geometry/octree/traversal/CameraPriorityEvaluator.cpp \
    src/geometry/octree/morton/MortonCode.cpp \
    src/geometry/octree/morton/MortonTraversalOrder.cpp \
    -o "$OUT"
"$OUT" 2>&1 | tee "$LOG_DIR/test_camera_priority.log"
test "${PIPESTATUS[0]}" -eq 0
