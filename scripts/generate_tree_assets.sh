#!/usr/bin/env bash
# Headless Tree Lab asset generation tool. Compiles tests/tree_asset_generator.cpp
# (CPU-only; no Vulkan, no app) and forwards all arguments to it.
#
# Examples:
#   scripts/generate_tree_assets.sh --canonical --root .
#   scripts/generate_tree_assets.sh --canonical --root . --write-models
#   scripts/generate_tree_assets.sh --species-library assets/trees/library \
#       --species banana-plant,canary-laurel,madeira-mahogany,madeira-til,madeira-heather,madeira-juniper \
#       --stages all --write-models
#   scripts/generate_tree_assets.sh --validation-library . --validation-manifest assets/trees/validation_catalogue.json
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/trees
OUT="${TMPDIR:-/tmp}/tree_asset_generator"
mkdir -p "$(dirname "$OUT")"

SDF_SRCS=$(find src/geometry/sdf -name '*.cpp' ! -name 'SatelliteDistance.cpp' | sort)
OCTREE_SRCS=$(find src/geometry/octree -maxdepth 1 -name '*.cpp' | sort)
TERRAIN_SRCS=$(find src/geometry/octree/terrain -maxdepth 1 -name '*.cpp' | sort)
MATH_SRCS=$(find src/core/math -maxdepth 1 -name '*.cpp' ! -name 'RasterHeightFunction.cpp' | sort)
GEOM_SRCS=$(find src/core/math/geometry -maxdepth 1 -name '*.cpp' | sort)

echo "=== building tree asset generator ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -I. -Ithird_party \
    tests/tree_asset_generator.cpp \
    src/world/trees/document/FoliageDocument.cpp \
    src/world/trees/document/TreeDocument.cpp \
    src/world/landmarks/document/ModelDocument.cpp \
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
    src/core/io/FileReader.cpp \
    src/world/trees/TreeGenerator.cpp \
    src/world/trees/TreeExportStats.cpp \
    src/world/trees/TreeValidationCatalog.cpp \
    src/world/trees/TreeParametersValidator.cpp \
    src/world/trees/AttractorField.cpp \
    src/world/trees/TreeGrowthEnvironment.cpp \
    src/world/trees/TreeSpatialGrid.cpp \
    src/world/trees/TreeGenerationConfig.cpp \
    src/world/trees/species/TreeAgeProfile.cpp \
    src/world/trees/species/TreeSpeciesRegistry.cpp \
    src/world/trees/species/TreeSpeciesPresets.cpp \
    src/core/io/DocumentJson.cpp \
    src/geometry/brushes/brush/SimpleBrush.cpp \
    src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.cpp \
    $SDF_SRCS $OCTREE_SRCS $TERRAIN_SRCS $MATH_SRCS $GEOM_SRCS \
    src/core/animation/AnimationJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    -lstb -lz -lpthread \
    src/core/memory/*.cpp \
    -o "$OUT"

echo "=== running ==="
"$OUT" "$@"
