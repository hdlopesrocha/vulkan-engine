#!/usr/bin/env bash
# Reproducible CPU-only benchmark for Phase 6B Task B camera priority
# evaluation. Writes camera_priority_benchmark.json and readable benchmark log
# under logs/camera-prioritized-morton/task-b/.
set -euo pipefail
cd "$(dirname "$0")/.."
LOG_DIR="${MORTON_TASK_B_LOG_DIR:-logs/camera-prioritized-morton/task-b}"
mkdir -p "$LOG_DIR"
OUT="${TMPDIR:-/tmp}/camera_priority_bench"
g++ -std=c++23 -O2 -Wall -Wextra -Werror -Wno-unused-parameter -I. -Ithird_party \
    tests/camera_priority_bench.cpp \
    src/geometry/octree/traversal/CameraPrioritySnapshot.cpp \
    src/geometry/octree/traversal/CellPriority.cpp \
    src/geometry/octree/traversal/CameraPriorityEvaluator.cpp \
    src/geometry/octree/morton/MortonCode.cpp \
    src/geometry/octree/morton/MortonTraversalOrder.cpp \
    -o "$OUT"
{
    echo "# Environment"
    uname -a
    g++ --version | head -1
    echo "build_flags=-std=c++23 -O2 -Wall -Wextra -Werror -Wno-unused-parameter"
    echo "hardware_threads=$(nproc)"
    grep -m1 'model name' /proc/cpuinfo || true
    echo
    "$OUT" "$LOG_DIR"
} 2>&1 | tee "$LOG_DIR/benchmark.log"
test "${PIPESTATUS[0]}" -eq 0
