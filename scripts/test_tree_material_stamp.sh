#!/usr/bin/env bash
# CPU contract test for botanical multi-material tree stamping: typed material
# domain resolution, TreeMaterialSlot mapping, immutable TreeMaterialBrush
# exact capsule/tie/BVH parity, semantic preflight before mutation, single vs
# multi-material one-geometry/one-apply stamping, legacy compatibility and
# procedural/legacy MSB encoding. No Vulkan device, window, bin/app or GPU
# required.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/opencode/tree_material_stamp_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building tree material stamp test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    -DTREE_MATERIAL_STAMP_TEST_SEAM \
    tests/tree_material_stamp_test.cpp \
    src/world/trees/TreeMaterialSlot.cpp \
    src/world/trees/TreeMaterialStampPlan.cpp \
    src/world/trees/TreeMaterialBrush.cpp \
    src/world/trees/TreeHandler.cpp \
    src/world/trees/TreeGeometry.cpp \
    src/world/trees/TreeGenerator.cpp \
    src/world/trees/AttractorField.cpp \
    src/world/trees/TreeGrowthEnvironment.cpp \
    src/world/trees/TreeSpatialGrid.cpp \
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
    $(find src/core/memory -maxdepth 1 -name '*.cpp' | sort) \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/FileReader.cpp \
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
    -o "$OUT"

echo "=== running ==="
mkdir -p logs/botanical-multi-material-stamping
"$OUT" | tee logs/botanical-multi-material-stamping/tree-material-stamp-test.log
