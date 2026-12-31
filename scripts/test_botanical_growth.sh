#!/usr/bin/env bash
# CPU contract test for Task 18 deterministic botanical growth animation.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/opencode/botanical_growth_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building botanical growth test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/botanical_growth_test.cpp \
    src/world/botanical/BotanicalLifeStage.cpp \
    src/world/botanical/BotanicalGrowthCurve.cpp \
    src/world/botanical/BotanicalGrowthProfile.cpp \
    src/world/botanical/BotanicalGrowthCatalog.cpp \
    src/world/botanical/BotanicalGrowthTimeline.cpp \
    src/world/botanical/BotanicalGrowthPlayer.cpp \
    src/world/botanical/BotanicalLayerType.cpp \
    src/world/botanical/BotanicalInvalidation.cpp \
    src/world/botanical/BotanicalSeed.cpp \
    src/world/botanical/BotanicalLayerConfig.cpp \
    src/world/botanical/BotanicalSpeciesDefinition.cpp \
    src/world/botanical/BotanicalSpeciesCatalog.cpp \
    src/world/botanical/BotanicalPlant.cpp \
    src/world/botanical/BotanicalPlantRuntime.cpp \
    src/world/botanical/BotanicalPlantBridge.cpp \
    src/world/botanical/BotanicalBranchLevel.cpp \
    src/world/botanical/BotanicalBranchModel.cpp \
    src/world/botanical/BotanicalBranchLod.cpp \
    src/world/botanical/BotanicalBranchProfile.cpp \
    src/world/botanical/BotanicalBranchCatalog.cpp \
    src/world/botanical/BotanicalBranchHierarchy.cpp \
    src/world/botanical/BotanicalRootModel.cpp \
    src/world/botanical/BotanicalRootOrder.cpp \
    src/world/botanical/BotanicalRootLod.cpp \
    src/world/botanical/BotanicalRootTerrain.cpp \
    src/world/botanical/BotanicalRootProfile.cpp \
    src/world/botanical/BotanicalRootCatalog.cpp \
    src/world/botanical/BotanicalRootSystem.cpp \
    src/world/botanical/BotanicalReproductiveStage.cpp \
    src/world/botanical/BotanicalFlowerModel.cpp \
    src/world/botanical/BotanicalFruitModel.cpp \
    src/world/botanical/BotanicalSeedModel.cpp \
    src/world/botanical/BotanicalReproductiveProfile.cpp \
    src/world/botanical/BotanicalReproductiveCatalog.cpp \
    src/world/botanical/BotanicalReproductiveSystem.cpp \
    src/world/trees/species/TreeAgeProfile.cpp \
    src/world/trees/species/TreeSpeciesRegistry.cpp \
    src/world/trees/species/TreeSpeciesPresets.cpp \
    src/world/trees/TreeParametersValidator.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/FileReader.cpp \
    -Wl,--allow-multiple-definition -lstb -lz -lpthread \
    src/world/trees/TreeParameters.cpp \
    src/world/botanical/BotanicalBarkMaterial.cpp \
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
    -o "$OUT"

echo "=== running ==="
mkdir -p logs/botanical-growth-animation
"$OUT" | tee logs/botanical-growth-animation/test.log
