#!/usr/bin/env bash
# CPU-only acceptance suite for Phase 4 persistence-aware chunk residency and
# Task 27 integration. No Vulkan/GPU/app code is compiled or linked.
set -euo pipefail
cd "$(dirname "$0")/.."
LOG_DIR="${PERSISTENCE_RESIDENCY_LOG_DIR:-logs/persistence-aware-chunk-residency}"
mkdir -p "$LOG_DIR"
OUT="${TMPDIR:-/tmp}/persistence_aware_chunk_residency_test"
SANITIZE_FLAGS=()
if [ "${PERSISTENCE_RESIDENCY_SANITIZE:-0}" = "1" ]; then
    SANITIZE_FLAGS=(-fsanitize=address,undefined -fno-omit-frame-pointer)
fi
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter \
    "${SANITIZE_FLAGS[@]}" -I. -Ithird_party \
    tests/persistence_aware_chunk_residency_test.cpp \
    src/geometry/octree/residency/*.cpp \
    src/geometry/octree/compression/*.cpp \
    src/geometry/octree/compression/gpu_types/*.cpp \
    src/geometry/sdf/primitives/BoxDistanceFunction.cpp \
    src/geometry/sdf/operations/MultiUnionDistanceFunction.cpp \
    src/geometry/sdf/core/SDF.cpp \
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
    src/geometry/octree/Octree.cpp \
    src/geometry/octree/OctreeAllocator.cpp \
    src/geometry/octree/OctreeFile.cpp \
    src/geometry/octree/OctreeNodeFile.cpp \
    src/geometry/octree/ChildBlock.cpp \
    src/geometry/octree/NodeOperationResult.cpp \
    src/geometry/octree/OctreeNode.cpp \
    src/geometry/octree/OctreeNodePayload.cpp \
    src/geometry/octree/OctreeNodePayloadPool.cpp \
    src/geometry/octree/OctreeNodePayloadAnalysis.cpp \
    src/geometry/octree/OctreeNodeData.cpp \
    src/geometry/octree/OctreeNodeFrame.cpp \
    src/geometry/octree/ShapeArgs.cpp \
    src/geometry/octree/Simplifier.cpp \
    src/geometry/octree/ThreadPool.cpp \
    src/core/math/BrushPainter.cpp \
    src/core/math/TextureCoordPainter.cpp \
    src/core/math/Math.cpp \
    src/core/math/geometry/AbstractBoundingBox.cpp \
    src/core/math/geometry/BoundingBox.cpp \
    src/core/math/geometry/BoundingCube.cpp \
    src/core/math/geometry/BoundingSphere.cpp \
    src/core/math/geometry/Geometry.cpp \
    src/core/math/geometry/Ray.cpp \
    src/core/math/geometry/Transformation.cpp \
    src/geometry/brushes/brush/SimpleBrush.cpp \
    src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.cpp \
    -pthread -lstb -lz \
    -o "$OUT"
export PERSISTENCE_RESIDENCY_TEST_DIR="$LOG_DIR/test-data"
"$OUT" 2>&1 | tee "$LOG_DIR/test_persistence_aware_chunk_residency.log"
test "${PIPESTATUS[0]}" -eq 0
