#!/usr/bin/env bash
# CPU contract test for Task 17 species-specific flowers/fruits/seeds.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/opencode/botanical_reproductive_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building botanical reproductive test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/botanical_reproductive_test.cpp \
    src/world/botanical/BotanicalReproductiveStage.cpp \
    src/world/botanical/BotanicalFlowerModel.cpp \
    src/world/botanical/BotanicalFruitModel.cpp \
    src/world/botanical/BotanicalSeedModel.cpp \
    src/world/botanical/BotanicalReproductiveProfile.cpp \
    src/world/botanical/BotanicalReproductiveCatalog.cpp \
    src/world/botanical/BotanicalReproductiveSystem.cpp \
    src/world/botanical/BotanicalBranchLevel.cpp \
    src/world/botanical/BotanicalBranchModel.cpp \
    src/world/botanical/BotanicalBranchLod.cpp \
    src/world/botanical/BotanicalBranchProfile.cpp \
    src/world/botanical/BotanicalBranchCatalog.cpp \
    src/world/botanical/BotanicalBranchHierarchy.cpp \
    src/world/botanical/BotanicalSeed.cpp \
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
mkdir -p logs/botanical-reproductive-structures
"$OUT" | tee logs/botanical-reproductive-structures/test.log
