#!/usr/bin/env bash
# Reproducible CPU-only benchmark for Phase 6B Task C hierarchical work queues
# and frame budgets. Writes hierarchical_work_queue_benchmark.json and a
# readable benchmark log under logs/camera-prioritized-morton/task-c/.
set -euo pipefail
cd "$(dirname "$0")/.."
LOG_DIR="${MORTON_TASK_C_LOG_DIR:-logs/camera-prioritized-morton/task-c}"
mkdir -p "$LOG_DIR"
OUT="${TMPDIR:-/tmp}/hierarchical_work_queue_bench"
g++ -std=c++23 -O2 -Wall -Wextra -Wshadow -Werror -Wno-unused-parameter \
    -I. -Ithird_party \
    tests/hierarchical_work_queue_bench.cpp \
    src/geometry/octree/traversal/CameraPrioritySnapshot.cpp \
    src/geometry/octree/traversal/CellPriority.cpp \
    src/geometry/octree/traversal/CameraPriorityEvaluator.cpp \
    src/geometry/octree/traversal/WorkIdentity.cpp \
    src/geometry/octree/traversal/SchedulerConfig.cpp \
    src/geometry/octree/traversal/HierarchicalWorkScheduler.cpp \
    src/geometry/octree/morton/MortonCode.cpp \
    src/geometry/octree/morton/MortonTraversalOrder.cpp \
    -o "$OUT"
{
    echo "# Environment"
    uname -a
    g++ --version | head -1
    echo "build_flags=-std=c++23 -O2 -Wall -Wextra -Wshadow -Werror -Wno-unused-parameter"
    echo "hardware_threads=$(nproc)"
    grep -m1 'model name' /proc/cpuinfo || true
    echo
    "$OUT" "$LOG_DIR"
} 2>&1 | tee "$LOG_DIR/benchmark.log"
test "${PIPESTATUS[0]}" -eq 0
