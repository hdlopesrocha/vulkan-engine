#!/usr/bin/env bash
# CPU-only Task E integration suite: residency-aware progressive scheduling,
# source identity/epoch invalidation, protected capture, real Phase 5B
# manager/store/pager and Task C/D public APIs.
set -euo pipefail
cd "$(dirname "$0")/.."
LOG_DIR="${MORTON_TASK_E_LOG_DIR:-logs/camera-prioritized-morton/task-e}"
mkdir -p "$LOG_DIR"
OUT="${TMPDIR:-/tmp}/progressive_residency_integration_test"
SANITIZE_FLAGS=()
if [ "${PROGRESSIVE_RESIDENCY_SANITIZE:-0}" = "1" ]; then
    SANITIZE_FLAGS=(-fsanitize=address,undefined -fno-omit-frame-pointer)
fi
if [ "${PROGRESSIVE_RESIDENCY_TSAN:-0}" = "1" ]; then
    SANITIZE_FLAGS=(-fsanitize=thread -fno-omit-frame-pointer)
fi
g++ -std=c++23 -O2 -Wall -Wextra -Werror -Wno-shadow -Wno-unused-parameter \
    "${SANITIZE_FLAGS[@]}" -I. -Ithird_party \
    tests/progressive_residency_integration_test.cpp \
    src/app/controllers/progressive/ProgressiveResidencyMapper.cpp \
    src/app/controllers/progressive/ProgressiveSourceIdentityProvider.cpp \
    src/app/controllers/progressive/ProgressiveResidencyCoordinator.cpp \
    src/geometry/octree/raymarch/OctreeRaymarchTable.cpp \
    src/geometry/octree/raymarch/progressive/ProgressiveChildGroup.cpp \
    src/geometry/octree/raymarch/progressive/ProgressiveNodeRecord.cpp \
    src/geometry/octree/raymarch/progressive/ProgressiveNodeSet.cpp \
    src/geometry/octree/raymarch/progressive/NodeSetDelta.cpp \
    src/geometry/octree/raymarch/progressive/ParentFallbackPolicy.cpp \
    src/geometry/octree/raymarch/progressive/ProgressiveOctreeCapture.cpp \
    src/geometry/octree/raymarch/progressive/ProgressiveRepresentationController.cpp \
    src/geometry/octree/raymarch/progressive/ProgressiveTableBuilder.cpp \
    src/geometry/octree/raymarch/progressive/ProgressiveTableParity.cpp \
    src/geometry/octree/residency/ChunkCodec.cpp \
    src/geometry/octree/residency/ChunkCodecOptions.cpp \
    src/geometry/octree/residency/ChunkError.cpp \
    src/geometry/octree/residency/ChunkFileHeader.cpp \
    src/geometry/octree/residency/ChunkKey.cpp \
    src/geometry/octree/residency/ChunkOctreeAttachment.cpp \
    src/geometry/octree/residency/ChunkPager.cpp \
    src/geometry/octree/residency/ChunkPagerConfig.cpp \
    src/geometry/octree/residency/ChunkResidencyLease.cpp \
    src/geometry/octree/residency/ChunkResidencyManager.cpp \
    src/geometry/octree/residency/ChunkResidencyPin.cpp \
    src/geometry/octree/residency/ChunkSnapshot.cpp \
    src/geometry/octree/residency/ChunkSnapshotBuilder.cpp \
    src/geometry/octree/residency/ChunkSource.cpp \
    src/geometry/octree/residency/ChunkStore.cpp \
    src/geometry/octree/residency/ChunkStoreManifest.cpp \
    src/geometry/octree/compression/*.cpp \
    src/geometry/octree/compression/gpu_types/*.cpp \
    src/geometry/octree/traversal/CameraPrioritySnapshot.cpp \
    src/geometry/octree/traversal/CellPriority.cpp \
    src/geometry/octree/traversal/CameraPriorityEvaluator.cpp \
    src/geometry/octree/traversal/WorkIdentity.cpp \
    src/geometry/octree/traversal/SchedulerConfig.cpp \
    src/geometry/octree/traversal/HierarchicalWorkScheduler.cpp \
    src/geometry/octree/morton/MortonCode.cpp \
    src/geometry/octree/morton/MortonTraversalOrder.cpp \
    src/geometry/octree/Octree.cpp \
    src/geometry/octree/OctreeAllocator.cpp \
    src/geometry/octree/ChildBlock.cpp \
    src/geometry/octree/NodeOperationResult.cpp \
    src/geometry/octree/OctreeNode.cpp \
    src/geometry/octree/OctreeNodePayload.cpp \
    src/geometry/octree/OctreeNodePayloadPool.cpp \
    src/geometry/octree/OctreeNodeData.cpp \
    src/geometry/octree/OctreeNodeFrame.cpp \
    src/geometry/octree/ShapeArgs.cpp \
    src/geometry/octree/Simplifier.cpp \
    src/geometry/octree/ThreadPool.cpp \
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
    src/core/memory/GpuMemoryAccounting.cpp \
    src/core/memory/MemoryRegionResidency.cpp \
    src/core/memory/MemoryBudgetController.cpp \
    src/core/memory/MemoryDiagnostics.cpp \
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
LOG_NAME="test_progressive_residency_integration.log"
if [ "${PROGRESSIVE_RESIDENCY_SANITIZE:-0}" = "1" ]; then
    LOG_NAME="test_progressive_residency_integration_sanitized.log"
fi
if [ "${PROGRESSIVE_RESIDENCY_TSAN:-0}" = "1" ]; then
    LOG_NAME="test_progressive_residency_integration_tsan.log"
fi
"$OUT" 2>&1 | tee "$LOG_DIR/$LOG_NAME"
test "${PIPESTATUS[0]}" -eq 0
