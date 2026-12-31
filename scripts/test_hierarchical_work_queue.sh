#!/usr/bin/env bash
# CPU-only acceptance suite for Phase 6B Task C: hierarchical frontier,
# priority queues consuming Task B, frame budgets, fairness, hysteresis,
# resumption, determinism and stress.
set -euo pipefail
cd "$(dirname "$0")/.."
LOG_DIR="${MORTON_TASK_C_LOG_DIR:-logs/camera-prioritized-morton/task-c}"
mkdir -p "$LOG_DIR"
OUT="${TMPDIR:-/tmp}/hierarchical_work_queue_test"
SANITIZE_FLAGS=()
if [ "${WORK_QUEUE_SANITIZE:-0}" = "1" ]; then
    SANITIZE_FLAGS=(-fsanitize=address,undefined -fno-omit-frame-pointer)
fi
g++ -std=c++23 -O2 -Wall -Wextra -Wshadow -Werror -Wno-unused-parameter \
    "${SANITIZE_FLAGS[@]}" -I. -Ithird_party \
    tests/hierarchical_work_queue_test.cpp \
    src/geometry/octree/traversal/CameraPrioritySnapshot.cpp \
    src/geometry/octree/traversal/CellPriority.cpp \
    src/geometry/octree/traversal/CameraPriorityEvaluator.cpp \
    src/geometry/octree/traversal/WorkIdentity.cpp \
    src/geometry/octree/traversal/SchedulerConfig.cpp \
    src/geometry/octree/traversal/HierarchicalWorkScheduler.cpp \
    src/geometry/octree/morton/MortonCode.cpp \
    src/geometry/octree/morton/MortonTraversalOrder.cpp \
    -o "$OUT"
LOG_NAME="test_hierarchical_work_queue.log"
if [ "${WORK_QUEUE_SANITIZE:-0}" = "1" ]; then
    LOG_NAME="test_hierarchical_work_queue_sanitized.log"
fi
"$OUT" 2>&1 | tee "$LOG_DIR/$LOG_NAME"
test "${PIPESTATUS[0]}" -eq 0
