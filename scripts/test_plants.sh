#!/usr/bin/env bash
# CPU-only desert plant test: Fibonacci helpers, plant catalogue metadata,
# deterministic generation for cactus/agave/yucca/sunflower and whole-plant
# capsule geometry packaging. No Vulkan device, window or assets.
#
# Usage: scripts/test_plants.sh
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/plant_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building plant test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/plant_test.cpp \
    src/world/plants/Fibonacci.cpp \
    src/world/plants/PlantFamily.cpp \
    src/world/plants/PlantGenerator.cpp \
    src/world/plants/PlantInfo.cpp \
    src/world/trees/TreeGeometry.cpp \
    src/world/trees/TreeHandler.cpp \
    src/world/trees/TreeMaterialStampPlan.cpp \
    src/world/trees/TreeMaterialSlot.cpp \
    src/world/trees/TreeMaterialBrush.cpp \
    src/world/botanical/BotanicalMaterialMode.cpp \
    src/world/botanical/BotanicalMaterialDomain.cpp \
    src/world/botanical/BotanicalProceduralBase.cpp \
    src/world/botanical/BotanicalLegacyImageLayer.cpp \
    src/world/botanical/BotanicalMaterialBinding.cpp \
    src/world/botanical/BotanicalMaterialCatalog.cpp \
    src/world/botanical/BotanicalBarkCatalog.cpp \
    src/world/botanical/BotanicalBarkModel.cpp \
    src/world/botanical/BotanicalBarkProfile.cpp \
    src/world/botanical/BotanicalWoodProfile.cpp \
    src/geometry/procedural/ProceduralTextureCatalog.cpp \
    src/geometry/procedural/ProceduralTextureDocument.cpp \
    src/geometry/procedural/ProceduralTextureFamily.cpp \
    src/geometry/procedural/ProceduralTextureSettings.cpp \
    src/geometry/procedural/ProceduralCompositionTechnique.cpp \
    src/geometry/procedural/ProceduralDisplacementEncoding.cpp \
    src/geometry/procedural/ProceduralSdfBounds.cpp \
    src/geometry/procedural/ProceduralCoordinateSpace.cpp \
    src/geometry/procedural/StadiumMaterialProfiles.cpp \
    src/geometry/materials/TextureSetDocument.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/FileReader.cpp \
    src/world/trees/TreeGenerator.cpp \
    src/world/trees/AttractorField.cpp \
    src/world/trees/TreeGrowthEnvironment.cpp \
    src/world/trees/TreeSpatialGrid.cpp \
    src/geometry/sdf/operations/MultiUnionDistanceFunction.cpp \
    src/geometry/sdf/primitives/SphereDistanceFunction.cpp \
    src/geometry/sdf/primitives/TaperedCapsuleDistanceFunction.cpp \
    src/geometry/sdf/core/SDF.cpp \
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
    src/world/trees/TreeParameters.cpp \
    src/core/memory/*.cpp \
    -o "$OUT"

echo "=== running ==="
"$OUT"
