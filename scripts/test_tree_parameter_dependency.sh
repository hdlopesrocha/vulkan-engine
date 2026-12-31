#!/usr/bin/env bash
# CPU contract test for Task 24 tree parameter geometry/material dependency
# separation: semantic binding defaults/validation, explicit comparisons and
# domain-separated hashes, legacy hash golden compatibility, bark
# appearance/morphology split, canonical botanical bridge mapping, foliage
# placement invariance, deterministic species geometry and TreeWidget
# material-preview refresh. No Vulkan device, window, bin/app or GPU required.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/opencode/tree_parameter_dependency_test"
mkdir -p "$(dirname "$OUT")"
mkdir -p logs/botanical-tree-parameter-dependency

echo "=== building tree parameter dependency test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Werror -Wno-unused-parameter \
    -I. -Ithird_party \
    tests/tree_parameter_dependency_test.cpp \
    src/world/trees/TreeParameters.cpp \
    src/world/trees/TreeParametersValidator.cpp \
    src/world/trees/TreeGenerationConfig.cpp \
    src/world/trees/TreeGenerator.cpp \
    src/world/trees/AttractorField.cpp \
    src/world/trees/TreeGrowthEnvironment.cpp \
    src/world/trees/TreeSpatialGrid.cpp \
    src/world/trees/species/TreeAgeProfile.cpp \
    src/world/trees/species/TreeSpeciesRegistry.cpp \
    src/world/trees/species/TreeSpeciesPresets.cpp \
    src/world/botanical/BotanicalBarkMaterial.cpp \
    src/world/botanical/BotanicalBarkCatalog.cpp \
    src/world/botanical/BotanicalBarkModel.cpp \
    src/world/botanical/BotanicalBarkProfile.cpp \
    src/world/botanical/BotanicalWoodProfile.cpp \
    src/world/botanical/BotanicalMaterialMode.cpp \
    src/world/botanical/BotanicalMaterialDomain.cpp \
    src/world/botanical/BotanicalProceduralBase.cpp \
    src/world/botanical/BotanicalLegacyImageLayer.cpp \
    src/world/botanical/BotanicalMaterialBinding.cpp \
    src/world/botanical/BotanicalMaterialCatalog.cpp \
    src/world/botanical/BotanicalLayerType.cpp \
    src/world/botanical/BotanicalInvalidation.cpp \
    src/world/botanical/BotanicalSeed.cpp \
    src/world/botanical/BotanicalLayerConfig.cpp \
    src/world/botanical/BotanicalSpeciesDefinition.cpp \
    src/world/botanical/BotanicalSpeciesCatalog.cpp \
    src/world/botanical/BotanicalPlant.cpp \
    src/world/botanical/BotanicalPlantRuntime.cpp \
    src/world/botanical/BotanicalPlantBridge.cpp \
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
    -pthread -lstb -lz \
    -o "$OUT"

echo "=== running ==="
"$OUT" | tee logs/botanical-tree-parameter-dependency/tree-parameter-dependency-test.log
