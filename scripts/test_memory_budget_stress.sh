#!/usr/bin/env bash
# CPU-only validation for Task 27 memory accounting, admission control, safe
# reconstructible-cache eviction, region residency, GPU lifetime accounting,
# graceful degradation and octree memory protection. No app/GPU/Vulkan.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/memory-management
OUT="${TMPDIR:-/tmp}/memory_budget_stress"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/memory_budget_stress.cpp \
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
    src/geometry/sdf/primitives/BoxDistanceFunction.cpp \
    src/geometry/sdf/operations/MultiUnionDistanceFunction.cpp \
    src/geometry/sdf/core/SDF.cpp \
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
"$OUT" | tee logs/memory-management/memory_budget_stress.log
