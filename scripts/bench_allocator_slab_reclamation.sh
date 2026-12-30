#!/usr/bin/env bash
# Reproducible CPU-only benchmark for stable-slab reclamation. Writes
# benchmark_raw.json and benchmark.log under logs/allocator-slab-reclamation/.
set -euo pipefail
cd "$(dirname "$0")/.."
LOG_DIR="${ALLOCATOR_SLAB_LOG_DIR:-logs/allocator-slab-reclamation}"
mkdir -p "$LOG_DIR"
OUT="${TMPDIR:-/tmp}/allocator_slab_reclamation_bench"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/allocator_slab_reclamation_bench.cpp \
    src/core/memory/MemoryCategory.cpp \
    src/core/memory/MemorySubsystem.cpp \
    src/core/memory/MemoryRegionId.cpp \
    src/core/memory/MemoryPressureLevel.cpp \
    src/core/memory/MemoryAllocationOutcome.cpp \
    src/core/memory/MemoryRequestPriority.cpp \
    src/core/memory/HostMemoryInfo.cpp \
    src/core/memory/MemoryBudgetConfig.cpp \
    src/core/memory/MemoryAccounting.cpp \
    src/core/memory/MemoryReservation.cpp \
    src/core/memory/GpuResourceKind.cpp \
    src/core/memory/GpuMemoryAccounting.cpp \
    src/core/memory/MemoryRegionResidency.cpp \
    src/core/memory/MemoryBudgetController.cpp \
    src/core/memory/MemoryDiagnostics.cpp \
    src/geometry/octree/OctreeAllocator.cpp \
    src/geometry/octree/ChildBlock.cpp \
    src/geometry/octree/OctreeNode.cpp \
    src/geometry/octree/OctreeNodePayload.cpp \
    src/geometry/octree/OctreeNodePayloadPool.cpp \
    -pthread \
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
