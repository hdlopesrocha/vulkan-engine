#!/usr/bin/env bash
# CPU acceptance suite for TASK 02: persistent Moon-local lunar octree,
# deterministic SDF lunar terrain, progressive LOD refinement, orbital
# movement invariance, existing ChunkResidencyManager disk paging/compression
# and Task 01 camera navigation / Animation Lab lunar body references.
# No Vulkan device or window is used.
#
# Usage: scripts/test_moon_persistent_octree.sh
set -euo pipefail
cd "$(dirname "$0")/.."

LOG_DIR="${MOON_OCTREE_LOG_DIR:-logs/moon-persistent-octree}"
mkdir -p "$LOG_DIR"
OUT="${TMPDIR:-/tmp}/opencode/lunar_octree_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building lunar octree test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter \
    -I. -Ithird_party \
    tests/lunar_octree_test.cpp \
    src/world/planetary/MoonTerrainParameters.cpp \
    src/world/planetary/MoonTerrainSdf.cpp \
    src/world/planetary/MoonTerrainRegionSdf.cpp \
    src/world/planetary/MoonLodSettings.cpp \
    src/world/planetary/MoonLodPolicy.cpp \
    src/world/planetary/MoonTerrainOctree.cpp \
    src/world/planetary/MoonChunkResidency.cpp \
    src/world/planetary/MoonQuiescenceGate.cpp \
    src/world/planetary/MoonToEarthJourney.cpp \
    src/core/animation/LunarBodyReference.cpp \
    src/core/animation/PlanetaryCameraTrajectory.cpp \
    src/core/animation/PlanetaryTrajectoryKey.cpp \
    src/core/planetary/CelestialBodyState.cpp \
    src/core/planetary/PlanetaryBodyId.cpp \
    src/core/planetary/PlanetaryFrameSystem.cpp \
    src/core/planetary/PlanetaryGeodeticCoordinate.cpp \
    src/core/planetary/PlanetaryReferenceFrame.cpp \
    src/core/planetary/PlanetaryRenderOrigin.cpp \
    src/core/planetary/PlanetaryRigidTransform.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/world/weather/MoonRuntime.cpp \
    src/world/weather/MoonSettings.cpp \
    src/geometry/octree/residency/*.cpp \
    src/geometry/octree/compression/*.cpp \
    src/geometry/octree/compression/gpu_types/*.cpp \
    src/geometry/sdf/core/SDF.cpp \
    src/geometry/sdf/primitives/BoxDistanceFunction.cpp \
    src/geometry/sdf/operations/MultiUnionDistanceFunction.cpp \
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

export MOON_OCTREE_TEST_DIR="$LOG_DIR"
export MOON_OCTREE_LOG_DIR="$LOG_DIR"
"$OUT" 2>&1 | tee "$LOG_DIR/lunar_octree_test.log"
test "${PIPESTATUS[0]}" -eq 0
