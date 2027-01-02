#!/usr/bin/env bash
# Build and run the Task 05 wildlife terrain-conforming locomotion, ground
# provider, multi-segment limb-chain, support, LOD/cache and compatibility suite.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/wildlife_terrain_contact_test"
LOG_DIR="logs/wildlife-anatomy-biomechanics-task05/tests"
mkdir -p "$LOG_DIR"

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -pthread -I. -Ithird_party \
    tests/wildlife_terrain_contact_test.cpp \
    src/world/wildlife/WildlifeSpeciesProfile.cpp \
    src/world/wildlife/WildlifeSpeciesCatalog.cpp \
    src/world/wildlife/WildlifeRenderSnapshot.cpp \
    src/world/wildlife/anatomy/WildlifeSpeciesAnatomy.cpp \
    src/world/wildlife/anatomy/WildlifeSpeciesAnatomyCatalog.cpp \
    src/world/wildlife/anatomy/WildlifeGaitProfile.cpp \
    src/world/wildlife/pose/WildlifeTransform.cpp \
    src/world/wildlife/pose/WildlifePoseInput.cpp \
    src/world/wildlife/pose/WildlifeGaitController.cpp \
    src/world/wildlife/pose/WildlifeArticulatedPose.cpp \
    src/world/wildlife/pose/WildlifePoseSolver.cpp \
    src/world/wildlife/ground/WildlifeAnalyticTerrain.cpp \
    src/world/wildlife/ground/WildlifeTerrainPatchProvider.cpp \
    src/world/wildlife/ground/WildlifeHeightFunctionGroundProvider.cpp \
    src/world/wildlife/ground/WildlifeColumnGridGroundProvider.cpp \
    src/world/wildlife/ground/WildlifeSdfOctreeGroundProvider.cpp \
    src/render/passes/wildlife/WildlifeRenderer.cpp \
    src/render/passes/wildlife/anatomy/WildlifeAnatomyBuilder.cpp \
    src/world/terrain/TerrainColumnGrid.cpp \
    src/core/math/HeightFunction.cpp \
    src/core/math/BrushPainter.cpp \
    src/core/math/TextureCoordPainter.cpp \
    src/core/math/Math.cpp \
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
    src/geometry/sdf/core/SDF.cpp \
    src/geometry/sdf/primitives/BoxDistanceFunction.cpp \
    src/geometry/octree/Octree.cpp \
    src/geometry/octree/OctreeAllocator.cpp \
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

"$OUT" 2>&1 | tee "$LOG_DIR/wildlife_terrain_contact_test.log"
