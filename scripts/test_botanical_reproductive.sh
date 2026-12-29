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
    -o "$OUT"

echo "=== running ==="
mkdir -p logs/botanical-reproductive-structures
"$OUT" | tee logs/botanical-reproductive-structures/test.log
