#!/usr/bin/env bash
# CPU-only acceptance suite for the native chunk store and bounded parallel
# pager (Phases 1-2 of disk-backed octree chunk residency). No Vulkan/GPU code
# is compiled or linked. Logs are written under logs/disk-backed-chunk-residency/.
set -euo pipefail
cd "$(dirname "$0")/.."
LOG_DIR="${CHUNK_RESIDENCY_LOG_DIR:-logs/disk-backed-chunk-residency}"
mkdir -p "$LOG_DIR"
OUT="${TMPDIR:-/tmp}/disk_backed_chunk_residency_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/disk_backed_chunk_residency_test.cpp \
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

# Source-level guard: the residency subsystem must not invoke the adaptive
# compression engine (native SDFCMP01 chunks are stored verbatim, never
# recompressed). The test executable above also links without needing the
# engine's compress() path.
if grep -R -n --include='*.cpp' --include='*.hpp' --include='*.h' --include='*.inl' \
    "SdfCompressionEngine" src/geometry/octree/residency >/dev/null 2>&1; then
    echo "FAIL: residency sources reference SdfCompressionEngine" >&2
    exit 1
fi

export CHUNK_RESIDENCY_TEST_DIR="$LOG_DIR"
"$OUT" 2>&1 | tee "$LOG_DIR/test_disk_backed_chunk_residency.log"
test "${PIPESTATUS[0]}" -eq 0
